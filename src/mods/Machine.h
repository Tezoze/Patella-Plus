// Machine.h: one Luau machine with its limits; every mod has its own, and the client's modules one together. Portable: the
// standard library and Luau. Used on one thread.

#pragma once

#include <chrono>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct lua_State;

namespace patella::mods {

struct TLimits {
	double CallMs = 50, LoadMs = 500;
	std::size_t Memory = std::size_t{64} << 20;
};

// UTF-8, one line, a few hundred characters at most: "main.luau:12: attempt to index nil with 'x'".
struct TError {
	std::string Text;
	// After TellStack: the calls that led to it, the last one first ("main.luau:12 in step"). Of more than 20 only the first and
	// the last, with "... 5 more" between them.
	std::vector<std::string> Stack;
};

// Runs Job(Data) on a thread with an 8 MB stack and waits for it; false: there is no such thread and Job didn't run. The
// compiler recurses deeply.
using TDeepStack = bool (*)(void (*Job)(void *), void *Data);

class TMachine {
public:
	TMachine(TLimits Limits, TDeepStack DeepStack);
	~TMachine();
	TMachine(const TMachine &) = delete;
	TMachine &operator=(const TMachine &) = delete;

	// For registering the API, before Seal.
	[[nodiscard]] lua_State *State() { return Lua; }
	// The API and the libraries, with the tables in them, are read-only from here on.
	void Seal();

	// Load and Call answer with an error inside a call of the same machine. When the time is over, an exception that is no
	// std::exception ends the call; it also passes the registered functions, which must not hold it up with catch (...).

	// Compiles the source and runs it. Each file has globals of its own, over the libraries and the API. Value: gets a reference
	// to what the file returned, its first value or nil, unless there is an error.
	std::optional<TError> Load(const std::string &FileName, std::string_view Source, int *Value = nullptr);
	// For require, called by a running script: compiles and runs the file, leaves its one value on T (nothing after an
	// error). The running call's time and memory limits stay in force, during it and after it.
	std::optional<TError> Require(lua_State *T, const std::string &FileName, std::string_view Source);
	// Calls the referenced function; Push puts the arguments on T and returns their number.
	std::optional<TError> Call(int Reference, const std::function<int(lua_State *T)> &Push);
	// During a call: runs the function that is on T below its Arguments, and puts its first result in their place, or nil. T goes on
	// after an error. The running call's time and memory limits stay in force, during it and after it.
	std::optional<TError> CallWithin(lua_State *T, int Arguments);

	// Whether errors get their Stack from now on, for the people who write mods. Runs none of the mod's code.
	void TellStack(bool Tells) { TellsStack = Tells; }

	// The running call ends at its next step, as if its time were over. Frees nothing.
	void EndCall() noexcept { Deadline = (TClock::time_point::min)(); }

	// The running call waited so long for something that isn't its work: it gets that much more time.
	void LeaveOut(double Ms) noexcept
	{
		if (Deadline != (TClock::time_point::min)()) Deadline += std::chrono::duration_cast<TClock::duration>(std::chrono::duration<double, std::milli>(Ms));
	}

	// All its calls so far, compiling included.
	[[nodiscard]] double SpentMs() const { return Spent; }
	[[nodiscard]] std::size_t UsedMemory() const { return Used; }

private:
	using TClock = std::chrono::steady_clock;
	class TTurn;
	class TInnerTurn;

	static void *Allocate(void *UserData, void *Block, std::size_t OldSize, std::size_t NewSize);
	static void Interrupt(lua_State *L, int CollectorState);
	bool TimeIsOver();
	void Collect();
	void CollectAfterCall();
	// Runs the function and its arguments on Thread; the results stay there.
	std::optional<TError> Resume(lua_State *Thread, lua_State *From, int Arguments, const std::string &FileName);
	std::optional<TError> RunFile(lua_State *From, const std::string &FileName, std::string_view Source, int *Value);
	TError Failure(lua_State *Thread, int Status, const std::string &FileName);

	// The calls of an error, however many are added: the first and the last of them, and the number of the others.
	class TFrames {
	public:
		void Add(std::string Frame);
		void Skip(std::size_t Frames);
		[[nodiscard]] std::vector<std::string> Lines() const;

	private:
		std::vector<std::string> First, Last;
		std::size_t Left = 0;
	};
	void ForgetPassing();
	static void AddCalls(TFrames &Frames, lua_State *Thread);

	TLimits Limits;
	TDeepStack DeepStack;
	std::size_t Used = 0;
	std::size_t Kept = 0;      // in use after the last full collection
	std::size_t Unchecked = 0; // bytes allocated since the allocator last looked at the time
	bool Limited = false;      // only while the mod's code runs
	bool Refused = false;      // an allocation, for want of memory
	bool TooLong = false;
	std::string TooLongText;
	bool TellsStack = false;
	// The error of the last file that require couldn't run: its calls are gone when the error reaches the call around it.
	std::string PassingText;
	TFrames PassingFrames;
	TClock::time_point Deadline;
	// The global tables with values that a function gives when asked (__index). Luau would read player.level only once, when it
	// loads a file.
	std::vector<std::string> LiveGlobals;
	int Depth = 0; // the running call and the requires inside it
	double Spent = 0;
	lua_State *Lua = nullptr;
};

} // namespace patella::mods
