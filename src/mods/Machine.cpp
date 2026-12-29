#include "mods/Machine.h"
#include "mods/Json.h"

#include <Luau/Common.h>
#include <Luau/BytecodeBuilder.h>
#include <Luau/Compiler.h>
#include <Luau/Parser.h>
#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <format>
#include <new>
#include <utility>
#include <vector>

namespace patella::mods {

namespace {

// ---- Luau's switches ----

struct TSwitch {
	std::string_view Name;
	bool Value;
};

// The switches of Luau that differ from its release. Never all of them: most guard unfinished work.
constexpr TSwitch LuauSwitches[] = {
	// The collector's pace after the heap shrank, as Collect makes it do: without it a negative growth becomes a huge one.
	{"LuauGcHeapShrinkFix", true},
};

void SetLuauSwitches()
{
	for (const TSwitch &Switch : LuauSwitches)
		for (Luau::FValue<bool> *Flag = Luau::FValue<bool>::list; Flag != nullptr; Flag = Flag->next)
			if (Switch.Name == Flag->name) Flag->value = Switch.Value;
}

// ---- Limits ----

// One string or table never gets larger: Luau's own functions go through all of it (searching, hashing, copying)
// without asking for the time.
constexpr std::size_t MaxBlock = std::size_t{16} << 20;
// The allocator looks at the time each time so much was asked for: an endless row of a .. b has no other check.
constexpr std::size_t CheckedAllocation = std::size_t{64} << 10;
// Files that load each other.
constexpr int MaxDepth = 32;

constexpr std::string_view TooLongMessage = "this took too long";

// Ends a call whose time is over. Luau catches only its own exceptions and std::exception, so this one passes every pcall,
// error handler and coroutine of the mod. A Lua error could be caught by each of the 20000 pcalls that may be open.
struct TTimeOver {};

// ---- Error texts ----

constexpr std::size_t MaxErrorText = 300;

// "main.luau:12: ", where L runs or stopped; empty in a function of the program alone.
std::string Position(lua_State *L)
{
	lua_Debug Info;
	for (int Level = 0; lua_getinfo(L, Level, "sl", &Info) != 0; ++Level)
		if (Info.currentline > 0) return std::format("{}:{}: ", Info.short_src, Info.currentline);
	return {};
}

// Text begins with "name:12: ".
bool HasPosition(std::string_view Text)
{
	const std::size_t Colon = Text.find(':');
	if (Colon == std::string_view::npos || Colon == 0) return false;
	const std::size_t End = Text.find_first_not_of("0123456789", Colon + 1);
	return End != std::string_view::npos && End > Colon + 1 && Text[End] == ':';
}

// One line of UTF-8, cut to MaxErrorText bytes.
std::string Readable(std::string_view Text)
{
	std::string Result;
	std::size_t Pos = 0;
	while (Pos < Text.size() && Result.size() < MaxErrorText) {
		std::size_t Length = 1;
		while (Length <= 4 && !IsValidUtf8(Text.substr(Pos, Length))) ++Length;
		if (Length > 4) {
			Result += '?';
			Length = 1;
		} else if (const auto First = static_cast<unsigned char>(Text[Pos]); First < 0x20 || First == 0x7F)
			Result += ' ';
		else
			Result += Text.substr(Pos, Length);
		Pos += Length;
	}
	if (Pos < Text.size()) Result += "...";
	return Result;
}

// What the error value on top of L says. Runs none of the mod's code (__tostring) and takes none of its memory.
std::string ErrorValueText(lua_State *L)
{
	const int Type = lua_gettop(L) > 0 ? lua_type(L, -1) : LUA_TNIL;
	if (Type == LUA_TSTRING) {
		std::size_t Size = 0;
		const char *Text = lua_tolstring(L, -1, &Size);
		return std::string(Text, (std::min)(Size, 2 * MaxErrorText));
	}
	if (Type == LUA_TNUMBER) return std::format("{}", lua_tonumber(L, -1));
	return std::format("an error without a text ({})", lua_typename(L, Type));
}

// Of a stack; the calls in the middle are left out.
constexpr std::size_t FirstFrames = 13;
constexpr std::size_t LastFrames = 7;
constexpr std::size_t MaxFunctionName = 60;

// ---- Luau's libraries, bounded ----
//
// Luau asks for the time (the interrupt) at every call and loop of Luau code and at every step of a pattern. Its C
// functions ask nobody, and one may call the next without any Luau code between them (__index = rawget). So those that
// can take long ask at their start, and those whose work isn't bounded by the size of one block ask as they go or refuse.

// Ends the running call when its time is over.
void CheckTime(lua_State *L)
{
	lua_callbacks(L)->interrupt(L, -1);
}

// The function that a replacement stands for is its first upvalue. It runs in the replacement's place: the same arguments,
// the same name in its error texts.
int CallOriginal(lua_State *L)
{
	return lua_tocfunction(L, lua_upvalueindex(1))(L);
}

int CheckedAtStart(lua_State *L)
{
	CheckTime(L);
	return CallOriginal(L);
}

std::string_view CheckedText(lua_State *L, int Argument)
{
	std::size_t Size = 0;
	const char *Text = luaL_checklstring(L, Argument, &Size);
	return {Text, Size};
}

// Searches Text for Needle and checks the time after every 64 KB of comparing.
class TSearch {
public:
	TSearch(lua_State *State, std::string_view InText, std::string_view For) : L(State), Text(InText), Needle(For) {}

	// Where the next Needle at From or later begins, or npos. Needle isn't empty.
	std::size_t Next(std::size_t From)
	{
		while (Text.size() - From >= Needle.size()) {
			const std::size_t Window = (std::min)(Text.size() - From - Needle.size() + 1, Piece);
			const void *Found = std::memchr(Text.data() + From, Needle.front(), Window);
			if (Found == nullptr) {
				Spend(Window);
				From += Window;
				continue;
			}
			const auto Distance = static_cast<std::size_t>(static_cast<const char *>(Found) - (Text.data() + From));
			Spend(Distance + 1);
			From += Distance;
			if (IsAt(From)) return From;
			++From;
		}
		return std::string_view::npos;
	}

private:
	static constexpr std::size_t Piece = std::size_t{64} << 10;

	bool IsAt(std::size_t From)
	{
		for (std::size_t Done = 0; Done < Needle.size(); Done += Piece) {
			const std::size_t Size = (std::min)(Needle.size() - Done, Piece);
			Spend(Size);
			if (std::memcmp(Text.data() + From + Done, Needle.data() + Done, Size) != 0) return false;
		}
		return true;
	}

	void Spend(std::size_t Bytes)
	{
		Compared += Bytes;
		if (Compared < Piece) return;
		Compared = 0;
		CheckTime(L);
	}

	lua_State *L;
	std::string_view Text, Needle;
	std::size_t Compared = 0;
};

// Luau's pattern functions ask at every step of the pattern, but x* first takes all it can in one step, and each capture
// copies and hashes its text.
constexpr std::size_t MaxPattern = std::size_t{64} << 10; // or format, for string.pack
constexpr std::size_t MaxReplacement = std::size_t{1} << 20;
constexpr std::size_t MaxPatternWork = 40'000'000; // characters of the text times what each may cost: some 30 ms

// Refuses the pattern (argument 2) when one step of it could take too long on the text (argument 1).
void CheckPattern(lua_State *L)
{
	CheckTime(L);
	const std::string_view Text = CheckedText(L, 1);
	const std::string_view Pattern = CheckedText(L, 2);
	if (Pattern.size() > MaxPattern) luaL_argerror(L, 2, "the pattern is too long");
	// Read the way Luau does; it finds the mistakes itself.
	const auto At = [Pattern](std::size_t Pos) { return Pos < Pattern.size() ? Pattern[Pos] : '\0'; };
	std::size_t LongestSet = 0;
	std::size_t Captures = 0;
	for (std::size_t Pos = 0; Pos < Pattern.size();) {
		if (At(Pos) == '%') {
			Pos += At(Pos + 1) == 'b' ? 4u : 2u;
		} else if (At(Pos) == '[') {
			const std::size_t Start = Pos;
			Pos += At(Pos + 1) == '^' ? 2u : 1u;
			do
				Pos += At(Pos) == '%' ? 2u : 1u;
			while (Pos < Pattern.size() && At(Pos) != ']');
			++Pos;
			LongestSet = (std::max)(LongestSet, Pos - Start);
		} else {
			if (At(Pos) == '(') ++Captures;
			++Pos;
		}
	}
	if (Text.size() > MaxPatternWork / (6 + LongestSet + Captures)) luaL_argerror(L, 1, "the text is too long for this pattern");
}

int StringMatch(lua_State *L)
{
	CheckPattern(L);
	return CallOriginal(L);
}

int StringGsub(lua_State *L)
{
	CheckPattern(L);
	if (lua_type(L, 3) == LUA_TSTRING && CheckedText(L, 3).size() > MaxReplacement) luaL_argerror(L, 3, "the replacement is too long");
	return CallOriginal(L);
}

int StringFind(lua_State *L)
{
	CheckTime(L);
	const std::string_view Text = CheckedText(L, 1);
	const std::string_view Needle = CheckedText(L, 2);
	const int From = luaL_optinteger(L, 3, 1);
	if (lua_toboolean(L, 4) == 0 && Needle.find_first_of("^$*+?.([%-") != std::string_view::npos) return StringMatch(L);
	// Counted from the end when negative; from the start when that is before it.
	const auto Size = static_cast<int>(Text.size());
	const int Start = (std::max)(From < 0 ? From + Size + 1 : From, 1) - 1;
	std::size_t Found = std::string_view::npos;
	if (Start <= Size) Found = Needle.empty() ? static_cast<std::size_t>(Start) : TSearch(L, Text, Needle).Next(static_cast<std::size_t>(Start));
	if (Found == std::string_view::npos) {
		lua_pushnil(L);
		return 1;
	}
	lua_pushinteger(L, static_cast<int>(Found + 1));
	lua_pushinteger(L, static_cast<int>(Found + Needle.size()));
	return 2;
}

int StringSplit(lua_State *L)
{
	CheckTime(L);
	const std::string_view Text = CheckedText(L, 1);
	const std::string_view Separator = lua_isnoneornil(L, 2) ? std::string_view(",") : CheckedText(L, 2);
	lua_newtable(L);
	int Count = 0;
	const auto Add = [&](std::string_view Part) {
		CheckTime(L);
		lua_pushlstring(L, Part.data(), Part.size());
		lua_rawseti(L, -2, ++Count);
	};
	if (Separator.empty()) {
		for (std::size_t Pos = 0; Pos < Text.size(); ++Pos) Add(Text.substr(Pos, 1));
		return 1;
	}
	TSearch Search(L, Text, Separator);
	std::size_t Start = 0;
	for (std::size_t Found = Search.Next(0); Found != std::string_view::npos; Found = Search.Next(Start)) {
		Add(Text.substr(Start, Found - Start));
		Start = Found + Separator.size();
	}
	Add(Text.substr(Start));
	return 1;
}

// table.sort's comparator where the mod gave a C function (the upvalue). debug.info hands it to the mod, which may call it with
// anything, or with nothing.
int CheckedLess(lua_State *L)
{
	CheckTime(L);
	lua_settop(L, 2);
	lua_pushvalue(L, lua_upvalueindex(1));
	lua_insert(L, 1);
	lua_call(L, 2, 1);
	return 1;
}

// Without a comparator Luau's own asks for the time (cmake/LuauPatch.cmake), and a Luau function does by returning.
int TableSort(lua_State *L)
{
	CheckTime(L);
	luaL_checktype(L, 1, LUA_TTABLE);
	if (lua_iscfunction(L, 2)) {
		lua_settop(L, 2);
		lua_pushcclosure(L, CheckedLess, "sort", 1);
	}
	return CallOriginal(L);
}

// Luau's own, asking for the time after every 1024 values: turning numbers into text is slow.
int TableConcat(lua_State *L)
{
	CheckTime(L);
	const std::string_view Separator = lua_isnoneornil(L, 2) ? std::string_view("") : CheckedText(L, 2);
	luaL_checktype(L, 1, LUA_TTABLE);
	const int First = luaL_optinteger(L, 3, 1);
	const int Last = lua_isnoneornil(L, 4) ? lua_objlen(L, 1) : luaL_checkinteger(L, 4);
	luaL_Strbuf Result;
	luaL_buffinit(L, &Result);
	for (long long Index = First; Index <= Last; ++Index) { // wider than Last, which may be the largest int
		if (Index % 1024 == 0) CheckTime(L);
		const int Type = lua_rawgeti(L, 1, static_cast<int>(Index));
		if (Type != LUA_TSTRING && Type != LUA_TNUMBER)
			luaL_error(L, "invalid value (%s) at index %d in table for 'concat'", luaL_typename(L, -1), static_cast<int>(Index));
		luaL_addvalue(&Result);
		if (Index < Last) luaL_addlstring(&Result, Separator.data(), Separator.size());
	}
	luaL_pushresult(&Result);
	return 1;
}

// string.pack, packsize and unpack: spaces and padding in the format cost time, and make nothing.
int StringPack(lua_State *L)
{
	CheckTime(L);
	if (CheckedText(L, 1).size() > MaxPattern) luaL_argerror(L, 1, "the format is too long");
	return CallOriginal(L);
}

int OsDate(lua_State *L)
{
	if (!lua_isnoneornil(L, 1) && CheckedText(L, 1).size() > 1000) luaL_argerror(L, 1, "the format is too long");
	return CallOriginal(L);
}

struct TReplacement {
	const char *Library; // "_G": the functions without a library
	const char *Name;
	lua_CFunction Function; // nullptr: there is none
};

constexpr TReplacement Replacements[] = {
	{"string", "find", StringFind},
	{"string", "split", StringSplit},
	{"string", "match", StringMatch},
	{"string", "gmatch", StringMatch},
	{"string", "gsub", StringGsub},
	{"string", "pack", StringPack},
	{"string", "packsize", StringPack},
	{"string", "unpack", StringPack},
	{"table", "sort", TableSort},
	{"table", "concat", TableConcat},
	{"os", "date", OsDate},
	{"_G", "next", CheckedAtStart},
	{"_G", "unpack", CheckedAtStart},
	{"_G", "tonumber", CheckedAtStart},
	// They would reach the read-only globals, and slow the machine down.
	{"_G", "getfenv", nullptr},
	{"_G", "setfenv", nullptr},
	// Its functions run in a C loop that swallows each one's error, the time's included.
	{"coroutine", "finally", nullptr},
};

// The compiler turns calls of these into instructions that ask for the time nowhere; they are to stay calls.
constexpr const char *PlainCalls[] = {"string.sub", "table.clear", "tonumber", "table.unpack", "unpack", nullptr};

// Puts Function in place of the field Name of the table on top, with the field's own function as its upvalue.
void Replace(lua_State *L, const char *Name, lua_CFunction Function)
{
	if (Function == nullptr) {
		lua_pushnil(L);
	} else {
		lua_rawgetfield(L, -1, Name);
		lua_pushcclosure(L, Function, Name, 1);
	}
	lua_rawsetfield(L, -2, Name);
}

void BoundLibraries(lua_State *L)
{
	for (const TReplacement &Replacement : Replacements) {
		lua_getglobal(L, Replacement.Library);
		Replace(L, Replacement.Name, Replacement.Function);
		lua_pop(L, 1);
	}
	// pairs returns the function that is its upvalue: the replaced next, too.
	lua_getglobal(L, "pairs");
	lua_getglobal(L, "next");
	lua_setupvalue(L, -2, 1);
	lua_pop(L, 1);
	for (const char *Library : {"string", "table", "utf8"}) {
		lua_getglobal(L, Library);
		lua_pushnil(L);
		while (lua_next(L, -2) != 0) {
			const auto IsReplaced = [&](const TReplacement &Replacement) {
				return std::strcmp(Replacement.Library, Library) == 0 && std::strcmp(Replacement.Name, lua_tostring(L, -2)) == 0;
			};
			const bool IsPlain = lua_iscfunction(L, -1) != 0 && std::ranges::none_of(Replacements, IsReplaced);
			lua_pop(L, 1);
			if (!IsPlain) continue;
			lua_pushvalue(L, -2);
			// The key stays below; setting a field that is there doesn't disturb lua_next.
			Replace(L, lua_tostring(L, -2), CheckedAtStart);
			lua_pop(L, 1);
		}
		lua_pop(L, 1);
	}
}

// Makes the table on top read-only, and the tables in it.
void Freeze(lua_State *L)
{
	if (lua_getreadonly(L, -1) != 0) return;
	lua_setreadonly(L, -1, 1);
	luaL_checkstack(L, 3, "the tables of the API are too deep");
	lua_pushnil(L);
	while (lua_next(L, -2) != 0) {
		if (lua_istable(L, -1)) Freeze(L);
		lua_pop(L, 1);
	}
}

// ---- Compiling ----

struct TCompileJob {
	std::string_view Source;
	const std::vector<std::string> &LiveGlobals;
	std::string Code; // empty: there was no memory for it
};

// Takes the attributes off all functions.
struct TPlainFunctions : Luau::AstVisitor {
	using Luau::AstVisitor::visit;
	bool visit(Luau::AstExprFunction *Function) override
	{
		Function->attributes = {};
		return true;
	}
};

std::string CompileError(const Luau::Location &Where, const char *What)
{
	return Luau::BytecodeBuilder::getError(std::format(":{}: {}", Where.begin.line + 1, What));
}

// What luau_compile does, except that the source has no say in the optimization. "--!optimize 2", "--!native" and @native
// ask for level 2, which copies functions into their callers: a small file then takes seconds and a gigabyte to compile.
std::string CompileSource(std::string_view Source, const std::vector<std::string> &LiveGlobals)
{
	std::vector<const char *> LiveNames;
	for (const std::string &Name : LiveGlobals) LiveNames.push_back(Name.c_str());
	LiveNames.push_back(nullptr);
	Luau::CompileOptions Options;
	Options.optimizationLevel = 1;
	Options.debugLevel = 1;
	Options.disabledBuiltins = PlainCalls;
	Options.mutableGlobals = LiveNames.data();
	Luau::Allocator Allocator;
	Luau::AstNameTable Names(Allocator);
	Luau::ParseResult Parsed = Luau::Parser::parse(Source.data(), Source.size(), Names, Allocator);
	if (!Parsed.errors.empty()) return CompileError(Parsed.errors.front().getLocation(), Parsed.errors.front().what());
	Parsed.hotcomments.clear();
	TPlainFunctions Plain;
	Parsed.root->visit(&Plain);
	try {
		Luau::BytecodeBuilder Code;
		Luau::compileOrThrow(Code, Parsed, Names, Options);
		return Code.getBytecode();
	} catch (const Luau::CompileError &Error) {
		return CompileError(Error.getLocation(), Error.what());
	}
}

void Compile(void *Data)
{
	auto *Job = static_cast<TCompileJob *>(Data);
	try {
		Job->Code = CompileSource(Job->Source, Job->LiveGlobals);
	} catch (const std::exception &) {
		Job->Code.clear();
	}
}

// Takes the thread of a run off the machine's stack when the run is over.
class TThread {
public:
	explicit TThread(lua_State *Main) : Lua(Main), Thread(lua_newthread(Main)) {}
	~TThread() { lua_pop(Lua, 1); }
	TThread(const TThread &) = delete;
	TThread &operator=(const TThread &) = delete;
	[[nodiscard]] lua_State *Get() const { return Thread; }

private:
	lua_State *Lua;
	lua_State *Thread;
};

} // namespace

// ---- One call ----

// The limits during one call of the host.
class TMachine::TTurn {
public:
	TTurn(TMachine &Owner, double Ms) : Machine(Owner), Started(TClock::now())
	{
		Machine.Deadline = Started + std::chrono::duration_cast<TClock::duration>(std::chrono::duration<double, std::milli>(Ms));
		Machine.Depth = 1;
	}
	~TTurn()
	{
		Machine.Depth = 0;
		Machine.Limited = false; // still set when an exception of a registered function ended the call
		Machine.CollectAfterCall();
		Machine.TooLong = false;
		Machine.TooLongText.clear();
		if (!Machine.PassingText.empty()) Machine.ForgetPassing();
		Machine.Spent += std::chrono::duration<double, std::milli>(TClock::now() - Started).count();
	}
	TTurn(const TTurn &) = delete;
	TTurn &operator=(const TTurn &) = delete;

private:
	TMachine &Machine;
	TClock::time_point Started;
};

// A file that the running call loads: its limits are the call's.
class TMachine::TInnerTurn {
public:
	explicit TInnerTurn(TMachine &Owner) : Machine(Owner)
	{
		Machine.Limited = false;
		++Machine.Depth;
	}
	~TInnerTurn()
	{
		// The script may go on after the error.
		if (Machine.Refused && !Machine.TooLong) Machine.Collect();
		--Machine.Depth;
		Machine.Limited = true;
	}
	TInnerTurn(const TInnerTurn &) = delete;
	TInnerTurn &operator=(const TInnerTurn &) = delete;

private:
	TMachine &Machine;
};

void TMachine::Collect()
{
	lua_gc(Lua, LUA_GCCOLLECT, 0);
	Refused = false;
	Kept = Used;
}

// Luau starts to collect only when the memory in use has doubled, which may be above the limit, and doesn't collect when
// an allocation is refused: a call would fail for want of the memory that the calls before it left as garbage.
void TMachine::CollectAfterCall()
{
	Kept = (std::min)(Kept, Used);
	const std::size_t Free = Limits.Memory - (std::min)(Kept, Limits.Memory);
	const bool IsFilling = Used > Limits.Memory / 2 && Used - Kept > Free / 4;
	if (Refused || TooLong || IsFilling) Collect();
}

TMachine::TMachine(TLimits GivenLimits, TDeepStack GivenDeepStack) : Limits(GivenLimits), DeepStack(GivenDeepStack)
{
	SetLuauSwitches();
	Lua = lua_newstate(Allocate, this);
	if (Lua == nullptr) throw std::bad_alloc();
	lua_callbacks(Lua)->userdata = this;
	lua_callbacks(Lua)->interrupt = Interrupt;
	luaL_openlibs(Lua);
	BoundLibraries(Lua);
}

TMachine::~TMachine()
{
	lua_close(Lua);
	assert(Used == 0);
}

void TMachine::Seal()
{
	lua_pushnil(Lua);
	while (lua_next(Lua, LUA_GLOBALSINDEX) != 0) {
		if (lua_istable(Lua, -1) && luaL_getmetafield(Lua, -1, "__index") != 0) {
			LiveGlobals.emplace_back(lua_tostring(Lua, -3));
			lua_pop(Lua, 1);
		}
		lua_pop(Lua, 1);
	}
	lua_pushvalue(Lua, LUA_GLOBALSINDEX);
	Freeze(Lua);
	lua_pop(Lua, 1);
	luaL_sandbox(Lua);
}

void *TMachine::Allocate(void *UserData, void *Block, std::size_t OldSize, std::size_t NewSize)
{
	auto &Machine = *static_cast<TMachine *>(UserData);
	if (NewSize == 0) {
		Machine.Used -= OldSize;
		std::free(Block);
		return nullptr;
	}
	// Never in the host's own calls: nobody catches the exception of a refused allocation there.
	if (NewSize > OldSize && Machine.Limited) {
		const std::size_t Growth = NewSize - OldSize;
		if (NewSize > MaxBlock || Machine.Used + Growth > Machine.Limits.Memory) {
			Machine.Refused = true;
			return nullptr;
		}
		Machine.Unchecked += Growth;
		if (Machine.Unchecked >= CheckedAllocation) {
			Machine.Unchecked = 0;
			if (TClock::now() >= Machine.Deadline) {
				Machine.TooLong = true;
				return nullptr;
			}
		}
	}
	void *Result = std::realloc(Block, NewSize);
	if (Result != nullptr) Machine.Used = Machine.Used - OldSize + NewSize;
	return Result;
}

bool TMachine::TimeIsOver()
{
	if (!TooLong && TClock::now() < Deadline) return false;
	TooLong = true;
	return true;
}

// Leaves the threads that ran as they are. Nothing resumes them again: to Luau they are still running.
void TMachine::Interrupt(lua_State *L, int CollectorState)
{
	auto &Machine = *static_cast<TMachine *>(lua_callbacks(L)->userdata);
	if (CollectorState >= 0 || !Machine.Limited || !Machine.TimeIsOver()) return;
	if (Machine.TooLongText.empty()) Machine.TooLongText = Position(L).append(TooLongMessage);
	throw TTimeOver();
}

TError TMachine::Failure(lua_State *Thread, int Status, const std::string &FileName)
{
	std::string Text;
	if (TooLong) {
		Text = TooLongText.empty() ? std::string(TooLongMessage) : TooLongText;
	} else if (Status == LUA_ERRMEM) {
		Text = "not enough memory";
	} else if (Status == LUA_YIELD || Status == LUA_BREAK) {
		Text = "coroutine.yield works only inside a coroutine";
	} else {
		Text = ErrorValueText(Thread);
	}
	if (!HasPosition(Text)) {
		std::string Where = Position(Thread);
		if (Where.empty() && !FileName.empty()) Where = FileName + ": ";
		Text.insert(0, Where);
	}
	TError Error{Readable(Text), {}};
	if (!TellsStack || Status == LUA_ERRSYNTAX) return Error;
	if (PassingText != Error.Text) ForgetPassing();
	AddCalls(PassingFrames, Thread);
	PassingText = Error.Text;
	Error.Stack = PassingFrames.Lines();
	return Error;
}

void TMachine::ForgetPassing()
{
	PassingText.clear();
	PassingFrames = {};
}

void TMachine::TFrames::Add(std::string Frame)
{
	if (Left == 0 && First.size() < FirstFrames) {
		First.push_back(std::move(Frame));
		return;
	}
	Last.push_back(std::move(Frame));
	if (Last.size() <= LastFrames) return;
	Last.erase(Last.begin());
	++Left;
}

void TMachine::TFrames::Skip(std::size_t Frames)
{
	Left += Frames + Last.size();
	Last.clear();
}

std::vector<std::string> TMachine::TFrames::Lines() const
{
	std::vector<std::string> Result = First;
	if (Left > 0) Result.push_back(std::format("... {} more", Left));
	Result.insert(Result.end(), Last.begin(), Last.end());
	return Result;
}

void TMachine::AddCalls(TFrames &Frames, lua_State *Thread)
{
	constexpr int Begin = static_cast<int>(FirstFrames);
	constexpr int End = static_cast<int>(LastFrames);
	const int Depths = lua_stackdepth(Thread);
	for (int Level = 0; Level < Depths; ++Level) {
		// There may be many thousands.
		if (Level == Begin && Depths > Begin + End) {
			Frames.Skip(static_cast<std::size_t>(Depths - Begin - End));
			Level = Depths - End;
		}
		lua_Debug Info;
		if (lua_getinfo(Thread, Level, "sln", &Info) == 0) break;
		std::string Frame;
		if (Info.currentline > 0) Frame = std::format("{}:{}", Info.short_src, Info.currentline);
		if (Info.name != nullptr) Frame += std::format("{}in {}", Frame.empty() ? "" : " ", std::string_view(Info.name).substr(0, MaxFunctionName));
		if (!Frame.empty()) Frames.Add(Readable(Frame));
	}
}

std::optional<TError> TMachine::Resume(lua_State *Thread, lua_State *From, int Arguments, const std::string &FileName)
{
	int Status = LUA_ERRMEM;
	Limited = true;
	try {
		Status = lua_resume(Thread, From, Arguments);
	} catch (const TTimeOver &) {
		// TooLong is set.
	} catch (const std::exception &) {
		// No memory for lua_resume's own error text.
	}
	Limited = false;
	if (Status == LUA_OK && !TooLong) return std::nullopt;
	return Failure(Thread, Status, FileName);
}

std::optional<TError> TMachine::RunFile(lua_State *From, const std::string &FileName, std::string_view Source, int *Value)
{
	const auto Refuse = [&FileName](std::string_view Reason) { return TError{Readable(std::format("{}: {}", FileName, Reason)), {}}; };
	// Compiled Luau begins with its version, and would be run unchecked.
	if (!Source.empty() && static_cast<unsigned char>(Source.front()) < 9) return Refuse("this is not a text");
	if (Source.starts_with("\xEF\xBB\xBF")) Source.remove_prefix(3);
	if (Depth > MaxDepth || lua_checkstack(Lua, 4) == 0) return Refuse("too many files that load each other");
	// Compiling can't be stopped, and a require that a metamethod calls comes without any check before it.
	if (TimeIsOver()) return Refuse(TooLongMessage);
	TCompileJob Job{Source, LiveGlobals, {}};
	if (DeepStack == nullptr || !DeepStack(Compile, &Job) || Job.Code.empty()) return Refuse("not enough memory to compile it");
	if (TimeIsOver()) return Refuse(TooLongMessage);
	if (Job.Code.size() > MaxBlock) return Refuse("this file is too large");

	const TThread Thread(Lua);
	luaL_sandboxthread(Thread.Get());
	if (luau_load(Thread.Get(), ("=" + FileName).c_str(), Job.Code.data(), Job.Code.size(), 0) != 0) return Failure(Thread.Get(), LUA_ERRSYNTAX, FileName);
	Job.Code = {};
	// The limit doesn't hold while Luau loads the code.
	if (Used > Limits.Memory) {
		Refused = true;
		return Refuse("not enough memory");
	}
	if (std::optional<TError> Error = Resume(Thread.Get(), From, 0, FileName)) return Error;
	if (Value != nullptr) {
		lua_settop(Thread.Get(), 1);
		*Value = lua_ref(Thread.Get(), 1);
	}
	if (From == nullptr) return std::nullopt;
	if (lua_gettop(Thread.Get()) != 1) return Refuse("a file for require must return one value");
	if (lua_checkstack(From, 1) == 0) return Refuse("not enough memory");
	lua_xmove(Thread.Get(), From, 1);
	return std::nullopt;
}

// Load and Call inside a call: each would begin with a fresh count of nested C calls, and overflow the program's stack.
std::optional<TError> TMachine::Load(const std::string &FileName, std::string_view Source, int *Value)
{
	if (Depth > 0) return TError{FileName + ": this can't be loaded during a call", {}};
	const TTurn Turn(*this, Limits.LoadMs);
	return RunFile(nullptr, FileName, Source, Value);
}

std::optional<TError> TMachine::Require(lua_State *T, const std::string &FileName, std::string_view Source)
{
	if (Depth == 0) return TError{FileName + ": require works only during a call", {}};
	const TInnerTurn Turn(*this);
	ForgetPassing(); // of an earlier file: the script went on after it
	return RunFile(T, FileName, Source, nullptr);
}

std::optional<TError> TMachine::Call(int Reference, const std::function<int(lua_State *T)> &Push)
{
	if (Depth > 0) return TError{"a call inside a call", {}};
	const TTurn Turn(*this, Limits.CallMs);
	if (lua_checkstack(Lua, 4) == 0) return TError{"not enough memory", {}};
	const TThread Thread(Lua);
	lua_getref(Thread.Get(), Reference);
	return Resume(Thread.Get(), nullptr, Push(Thread.Get()), {});
}

std::optional<TError> TMachine::CallWithin(lua_State *T, int Arguments)
{
	if (Depth == 0) return TError{"a call within none", {}};
	const TInnerTurn Turn(*this);
	ForgetPassing();
	const int At = lua_gettop(T) - Arguments; // the function's place, and the result's
	if (Depth > MaxDepth || lua_checkstack(Lua, 4) == 0) {
		lua_settop(T, At - 1);
		lua_pushnil(T);
		return TError{"too many calls inside each other", {}};
	}
	const TThread Thread(Lua);
	lua_xmove(T, Thread.Get(), Arguments + 1);
	std::optional<TError> Error = Resume(Thread.Get(), T, Arguments, {});
	if (!Error && lua_gettop(Thread.Get()) > 0) {
		lua_settop(Thread.Get(), 1);
		lua_xmove(Thread.Get(), T, 1);
	}
	lua_settop(T, At); // nil where there is none
	return Error;
}

} // namespace patella::mods
