#include "mods/ModuleSet.h"

#include <lua.h>
#include <lualib.h>

#include <algorithm>
#include <format>
#include <iterator>
#include <limits>
#include <system_error>

namespace patella::mods {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t MaxMemory = std::size_t{128} << 20; // of all modules together

std::string PlainId(const TPackage &Package) { return Package.Id.starts_with('@') ? Package.Id.substr(1) : Package.Id; }

// ---- The order ----

// Puts what each needs before it, from the first by name on.
class TOrder {
public:
	explicit TOrder(std::span<const TPackage> Packages)
	{
		for (const TPackage &Package : Packages) {
			const std::string Id = PlainId(Package);
			ById.emplace(Id, &Package);
			if (!Package.Replaces.empty()) Replaced.emplace(Package.Replaces, Id);
		}
	}

	bool Make()
	{
		return std::ranges::all_of(ById, [this](const auto &Entry) { return Add(Entry.first); });
	}

	std::vector<std::string> Ids;
	std::string Problem;
	std::vector<std::string> Guilty; // the ring, or the one whose need is missing

private:
	bool Add(const std::string &Id)
	{
		if (std::ranges::contains(Ids, Id)) return true;
		if (const auto Begin = std::ranges::find(Open, Id); Begin != Open.end()) {
			Guilty.assign(Begin, Open.end());
			Problem = "module.json: \"needs\" goes in a circle: ";
			for (const std::string &Name : Guilty) Problem += Name + ", ";
			Problem += Id;
			return false;
		}
		Open.push_back(Id);
		for (const std::string &Need : ById.find(Id)->second->Needs) {
			const auto Other = Replaced.find(Need);
			const std::string &Its = Other == Replaced.end() ? Need : Other->second;
			if (!ById.contains(Its)) {
				Guilty = {Id};
				Problem = std::format("needs \"{}\", which isn't there", Need);
				return false;
			}
			if (!Add(Its)) return false;
		}
		Open.pop_back();
		Ids.push_back(Id);
		return true;
	}

	std::map<std::string, const TPackage *> ById;
	std::map<std::string, std::string> Replaced;
	std::vector<std::string> Open; // each needed by the one before it
};

// ---- Files ----

// A module's files, with the texts that fit one. A file that its editor has emptied to write it anew is no module's.
class TModuleFiles final : public IPackageFiles {
public:
	explicit TModuleFiles(std::shared_ptr<IPackageFiles> InFiles) : Files(std::move(InFiles)) {}
	std::expected<std::string, std::string> Key(std::string_view Name) override { return Reworded(Files->Key(Name)); }
	std::expected<std::string, std::string> Read(std::string_view Name, std::uintmax_t MaxMB) override
	{
		std::expected<std::string, std::string> Bytes = Reworded(Files->Read(Name, MaxMB));
		if (!Bytes || !Bytes->empty() || !(Name.ends_with(".luau") || Name.ends_with(".rml") || Name == "module.json")) return Bytes;
		try {
			return std::unexpected(std::format("\"{}\" is empty: it isn't saved yet", Name));
		} catch (...) {
			return std::unexpected(std::string("it is empty")); // short enough to need no memory
		}
	}

private:
	static std::expected<std::string, std::string> Reworded(std::expected<std::string, std::string> Answer)
	{
		constexpr std::string_view Mods = "the mod's folder";
		if (Answer) return Answer;
		try {
			if (const std::size_t Place = Answer.error().find(Mods); Place != std::string::npos) Answer.error().replace(Place, Mods.size(), "the module's folder");
		} catch (...) {
			// No memory: as it is.
		}
		return Answer;
	}

	std::shared_ptr<IPackageFiles> Files;
};

// A text without the module's own name in front of its file: "corelib/main.luau:3: ..." for corelib.
std::string Within(const std::string &Id, std::string_view Text)
{
	if (Text.starts_with(Id) && Text.substr(Id.size()).starts_with('/')) Text.remove_prefix(Id.size() + 1);
	return std::string(Text);
}

// In the place of the files of a folder that can't be read: unlike any that can.
constexpr std::uintmax_t LockedSize = (std::numeric_limits<std::uintmax_t>::max)();
std::vector<TStamp> LockedFiles(const fs::path &Folder) { return {{Folder, LockedSize, {}}}; }
bool IsLocked(const std::vector<TStamp> &Files) { return Files.size() == 1 && Files.front().Size == LockedSize; }
std::string LockedText(std::string_view Id) { return std::format("modules/{} can't be read, or has too many files", Id); }
constexpr int LooksBeforeTelling = 2; // it may be over at the next

// Saved as empty: the editor isn't done. What was there counts on, and a new one isn't there yet.
std::vector<TStamp> WithoutEmpty(std::vector<TStamp> Files, const std::vector<TStamp> &Before)
{
	std::vector<TStamp> Result;
	for (TStamp &File : Files) {
		if (File.Size == 0) {
			const auto Old = std::ranges::find(Before, File.File, &TStamp::File);
			if (Old == Before.end()) continue;
			File = *Old;
		}
		Result.push_back(std::move(File));
	}
	return Result;
}

} // namespace

bool IsAlwaysNeeded(std::string_view Id) { return Id == ScreenModule || Id == StartModule || std::ranges::contains(DialogKinds, Id, &TDialogKind::Module); }

std::string TSetDialogs::Claim(TModContext &Owner, std::string_view Its, int Handler)
{
	if (!std::ranges::contains(DialogKinds, Its, &TDialogKind::Name)) return std::format("the client has no dialog \"{}\"", Its.substr(0, 60));
	if (Changes >= 500) return "too many claims"; // their handlers stay as long as the set
	++Changes;
	Claims.insert_or_assign(std::string(Its), TClaim{&Owner, Handler});
	return {};
}

const TSetDialogs::TClaim *TSetDialogs::Find(std::string_view Its) const
{
	const auto Found = Claims.find(Its);
	return Found == Claims.end() ? nullptr : &Found->second;
}

std::expected<std::vector<std::string>, std::string> LoadOrder(std::span<const TPackage> Packages)
{
	TOrder Order(Packages);
	if (!Order.Make()) return std::unexpected(std::move(Order.Problem));
	for (std::string &Id : Order.Ids) Id.insert(0, 1, '@');
	return std::move(Order.Ids);
}

const TModule *TModulePlan::Find(std::string_view Id) const
{
	const auto Found = std::ranges::find(Modules, Id, &TModule::Id);
	return Found == Modules.end() ? nullptr : &*Found;
}

// ---- The shelf: what there is ----

bool TModuleShelf::HasOwn(std::string_view Id) const { return std::ranges::contains(Own, Id, &TOwnFile::Module); }

void TModuleShelf::Open(bool InOwnOnly)
{
	OwnOnly = InOwnOnly;
	if (!std::exchange(IsOpen, true) && !OwnOnly) Update();
}

void TModuleShelf::Update()
{
	std::set<std::string, std::less<>> Now;
	for (const auto &[Id, State] : UpdateModules(Folder, Own))
		if (State == TModuleState::Unwritable) Now.insert(Id);
	Unwritable = std::move(Now);
}

// The client's and the player's, by name.
std::vector<std::string> TModuleShelf::Ids() const
{
	std::set<std::string> All;
	for (const TOwnFile &File : Own) All.emplace(File.Module);
	for (const auto &[Id, Files] : Seen) All.insert(Id);
	return {All.begin(), All.end()};
}

TModuleState TModuleShelf::StateNow(const std::string &Id) const
{
	const TModuleState State = ModuleState(Folder, Id, Own);
	// Own is what ModuleState says of one that is older, too, and Removed of one that the client could not write.
	const bool IsOld = Unwritable.contains(Id) && (State == TModuleState::Own || (State == TModuleState::Removed && !WereThere.contains(Id)));
	return IsOld ? TModuleState::Unwritable : State;
}

std::shared_ptr<IPackageFiles> TModuleShelf::FilesOf(const std::string &Id, bool IsInFolder) const
{
	if (!IsInFolder) return std::make_shared<TModuleFiles>(OwnPackageFiles(Id, Own));
	TPackage Place;
	Place.Folder = Folder / FromUtf8(Id);
	return std::make_shared<TModuleFiles>(FolderFiles(std::move(Place)));
}

TModule TModuleShelf::MakeModule(const std::string &Id, bool IsInFolder, bool IsChanged) const
{
	TModule Module{Id, {}, FilesOf(Id, IsInFolder), IsInFolder, IsChanged};
	Module.Package = ReadModule(*Module.Files, Id);
	Module.Package.Id = "@" + Id; // also when module.json can't be read
	return Module;
}

// ---- Looking ----

const std::vector<TStamp> &TModuleShelf::FilesIn(const TStamps &Stamps, std::string_view Id)
{
	static const std::vector<TStamp> None;
	const auto Found = Stamps.find(Id);
	return Found == Stamps.end() ? None : Found->second;
}

// Whether the folder is a module's, also where nobody can tell.
bool TModuleShelf::IsModuleThere(const std::string &Id) const
{
	std::error_code Error;
	return HasOwn(Id) || fs::exists(Folder / FromUtf8(Id) / "module.json", Error) || Error;
}

// Nothing where the folder modules/ itself can't be read, for example while it is away.
std::optional<TModuleShelf::TStamps> TModuleShelf::ReadStamps() const
{
	TStamps Result;
	std::error_code Error;
	for (fs::directory_iterator Entry(Folder, Error), End; !Error && Entry != End; Entry.increment(Error)) {
		std::string Name;
		try {
			Name = ToUtf8(Entry->path().filename());
		} catch (const std::system_error &) {
			continue; // no module has such a name
		}
		if (Name.starts_with('.') || IsSetAside(Name)) continue;
		std::error_code Wrong; // of this one alone
		const fs::file_status Status = Entry->symlink_status(Wrong);
		if (Wrong == std::errc::no_such_file_or_directory) continue;
		if (Wrong) {
			Result.emplace(std::move(Name), LockedFiles(Entry->path()));
			continue;
		}
		if (IsLink(Entry->path(), Status)) {
			Result.emplace(std::move(Name), std::vector<TStamp>()); // it isn't followed
			continue;
		}
		if (!fs::is_directory(Status)) continue;
		std::optional<std::vector<TStamp>> Files = StampsOf(Entry->path());
		if (!Files) {
			Result.emplace(std::move(Name), LockedFiles(Entry->path()));
			continue;
		}
		std::vector<TStamp> Its = WithoutEmpty(std::move(*Files), FilesIn(Seen, Name));
		Result.emplace(std::move(Name), std::move(Its));
	}
	if (Error) return std::nullopt;
	return Result;
}

// Times: as so many looks.
void TModuleShelf::NoteFolders(const TStamps &Now, int Times)
{
	for (const auto &[Id, Files] : Now) {
		WereThere.insert(Id);
		if (IsLocked(Files)) Locked[Id] += Times;
	}
	const auto IsOver = [&Now](const std::string &Id) { return !IsLocked(FilesIn(Now, Id)); };
	std::erase_if(Locked, [&](const auto &Entry) { return IsOver(Entry.first); });
	std::erase_if(ToldLocked, IsOver);
}

std::vector<TModuleShelf::TLine> TModuleShelf::TakeLocked()
{
	std::vector<TLine> Lines;
	for (const auto &[Id, Times] : Locked)
		if (Times >= LooksBeforeTelling && !Off.contains(Id) && !ToldLocked.contains(Id) && IsModuleThere(Id)) Lines.push_back({Id, LockedText(Id), {}});
	for (const TLine &Line : Lines) ToldLocked.insert(Line.Module);
	return Lines;
}

TModuleShelf::TNews TModuleShelf::Look()
{
	if (OwnOnly) return TNews::None;
	std::optional<TStamps> Now = ReadStamps();
	if (!Now) return TNews::None;
	NoteFolders(*Now, 1);
	for (auto &[Id, Files] : *Now)
		if (IsLocked(Files) && Seen.contains(Id)) Files = FilesIn(Seen, Id);
	const auto HasInfo = [](const std::vector<TStamp> &Files) { return std::ranges::any_of(Files, [](const TStamp &File) { return File.File.filename() == "module.json"; }); };
	std::set<std::string> All;
	for (const TStamps *Stamps : {&std::as_const(Seen), &std::as_const(*Now)})
		for (const auto &[Id, Files] : *Stamps) All.insert(Id);
	TNews News = TNews::None;
	for (const std::string &Id : All) {
		const std::vector<TStamp> &Old = FilesIn(Seen, Id), &New = FilesIn(*Now, Id);
		if (News == TNews::Files || Off.contains(Id) || (Seen.contains(Id) == Now->contains(Id) && Old == New)) continue;
		if (!HasOwn(Id) && !HasInfo(Old) && !HasInfo(New)) continue; // some folder of the player's
		const TModule *Module = Accepted.Find(Id);
		const bool IsStyle = IsRunning && Module != nullptr && Module->IsInFolder && IsStyleChange(Old, New) && IsStyleChange(FilesIn(Taken, Id), New);
		News = IsStyle ? TNews::Styles : TNews::Files;
	}
	Seen = std::move(*Now);
	return News;
}

bool TModuleShelf::HasNewFiles(const std::string &Id) const { return FilesIn(Seen, Id) != FilesIn(Taken, Id); }
bool TModuleShelf::HasNewer() const
{
	return HasFolder && std::ranges::any_of(Accepted.Modules, [this](const TModule &Module) { return Module.IsInFolder && HasNewFiles(Module.Id); });
}

// ---- A start ----

bool TModuleShelf::Begin(TWhy InWhy)
{
	// What can fail comes first, and nothing is lost when it does.
	std::map<std::string, TModuleState, std::less<>> Now;
	std::optional<TStamps> Files;
	if (!OwnOnly) Files = ReadStamps(); // before the files are read: what is saved while the modules start is seen at the next look
	const bool IsThere = Files.has_value();
	// Of a set that failed no one knows whether it can go on; any other waits for the folder.
	if (!IsThere && IsRunning && InWhy != TWhy::Failed && std::ranges::any_of(Accepted.Modules, &TModule::IsInFolder)) {
		std::set<std::string, std::less<>> Changed;
		std::ranges::set_symmetric_difference(Off, OffThen, std::inserter(Changed, Changed.end()));
		Waiting = std::move(Changed);
		return false;
	}
	if (IsThere) {
		const auto IsNewlyLocked = [this](const auto &Entry) { return IsLocked(Entry.second) && Seen.contains(Entry.first) && !IsLocked(FilesIn(Seen, Entry.first)); };
		// It may have been but for a moment.
		if (std::ranges::any_of(*Files, IsNewlyLocked))
			if (std::optional<TStamps> Again = ReadStamps()) Files = std::move(Again);
		const auto IsBack = [&](const std::string &Id) { return IsLocked(FilesIn(Taken, Id)) && !IsLocked(FilesIn(*Files, Id)); };
		if (!HasFolder || std::ranges::any_of(Unwritable, IsBack)) {
			Update(); // as at the start of the client, when it could not
			if (std::optional<TStamps> Again = ReadStamps()) Files = std::move(Again);
		}
		NoteFolders(*Files, LooksBeforeTelling);
		for (const TOwnFile &File : Own) {
			const std::string Id(File.Module);
			if (Now.contains(Id)) continue;
			TModuleState State = StateNow(Id);
			// It went since it was listed. The next look knows whether it stays away.
			const auto Its = Files->find(Id);
			if (State == TModuleState::Removed && Its != Files->end()) Its->second = LockedFiles(Folder / FromUtf8(Id));
			if (Its != Files->end() && IsLocked(Its->second)) State = TModuleState::Unwritable;
			Now.emplace(Id, State);
		}
	}
	TRefusals Old = Refused;
	std::set<std::string, std::less<>> OffNow = Off;
	Before = std::move(Old);
	OffThen = std::move(OffNow);
	Waiting.clear();
	Why = InWhy;
	if (Why == TWhy::Saved) Refused.clear();
	HasFolder = IsThere;
	States = std::move(Now);
	Seen = Files ? std::move(*Files) : TStamps(); // so that a look finds all of them new when the folder is back
	return true;
}

TModulePlan TModuleShelf::Plan() const
{
	TModulePlan Result;
	const auto Fail = [&Result](std::vector<std::string> Modules, std::string Text) {
		Result.Fault = TModuleFault{std::move(Modules), {}, std::move(Text), {}, false};
		return Result;
	};
	// Who could run, by name.
	std::map<std::string, TModule> Found;
	for (const std::string &Id : Ids()) {
		const bool IsOwn = HasOwn(Id);
		const auto Refusal = Refused.find(Id);
		const auto State = States.find(Id);
		const TModuleState Its = !HasFolder ? TModuleState::Unwritable : State == States.end() ? TModuleState::Changed
																							   : State->second;
		if (!IsOwn && !Seen.contains(Id)) continue;
		if (!IsOwn && !HasFolder) continue;
		if (Off.contains(Id)) {
			Result.Notes.emplace(Id, TModuleNote{"off"});
		} else if (Refusal != Refused.end() && Refusal->second.IsOut) {
			Result.Notes.emplace(Id, TModuleNote{Refusal->second.Note, true});
		} else if (Refusal != Refused.end()) {
			Found.emplace(Id, MakeModule(Id, false, false));
			Result.Notes.emplace(Id, TModuleNote{Refusal->second.Note, true});
		} else if (Its == TModuleState::Removed) {
			Result.Notes.emplace(Id, TModuleNote{"removed by you"});
		} else if (Its == TModuleState::Unwritable) {
			Found.emplace(Id, MakeModule(Id, false, false));
			const bool IsUnread = IsLocked(FilesIn(Seen, Id));
			// An unchanged one that the client can't bring up to date is no error. Anything else may be the player's: a link, for example.
			const TModuleState There = HasFolder ? ModuleState(Folder, Id, Own) : TModuleState::Own;
			const bool IsError = IsUnread || (There != TModuleState::Own && There != TModuleState::Removed);
			if (!OwnOnly) Result.Notes.emplace(Id, TModuleNote{std::format("the client's own runs: {}", IsUnread ? LockedText(Id) : std::format("modules/{} can't be read or written", Id)), IsError});
		} else if (!IsOwn && !IsModuleId(Id)) {
			Result.Notes.emplace(Id, TModuleNote{"the folder's name must be 1 to 40 of a-z, 0-9, - and _", true});
		} else if (IsLocked(FilesIn(Seen, Id)) && IsModuleThere(Id)) {
			Result.Notes.emplace(Id, TModuleNote{"did not start: " + LockedText(Id), true});
		} else {
			std::error_code Error;
			const fs::path Place = Folder / FromUtf8(Id);
			if (!IsOwn && IsLink(Place, fs::symlink_status(Place, Error))) {
				Result.Notes.emplace(Id, TModuleNote{"a link, not a folder", true});
				continue;
			}
			TModule Module = MakeModule(Id, true, Its != TModuleState::Own);
			if (IsOwn || fs::exists(Place / "module.json", Error))
				Found.emplace(Id, std::move(Module));
			else
				Result.Notes.emplace(Id, TModuleNote{Module.Package.Problem}); // some folder of the player's
		}
	}
	for (const auto &[Id, Module] : Found)
		if (!Module.Package.Problem.empty()) return Fail({Id}, Module.Package.Problem);

	// Who takes whose place. One whose own place is taken takes none: so first those that nobody replaces.
	std::set<std::string> Undecided;
	for (const auto &[Id, Module] : Found) Undecided.insert(Id);
	while (!Undecided.empty()) {
		const auto IsSafe = [&](const std::string &Id) { return std::ranges::none_of(Undecided, [&](const std::string &Other) { return Other != Id && Found.find(Other)->second.Package.Replaces == Id; }); };
		const auto Safe = std::ranges::find_if(Undecided, IsSafe);
		const std::string Id = Safe != Undecided.end() ? *Safe : *Undecided.begin();
		Undecided.erase(Id);
		const std::string &Its = Found.find(Id)->second.Package.Replaces;
		if (Its.empty()) continue;
		if (const auto Other = Result.Replaced.find(Its); Other != Result.Replaced.end()) return Fail({Id}, std::format("\"{}\" replaces \"{}\" already", Other->second, Its));
		Result.Replaced.emplace(Its, Id);
		if (Found.contains(Its)) Result.Notes.insert_or_assign(Its, TModuleNote{std::format("replaced by \"{}\"", Id)});
		Undecided.erase(Its);
	}
	for (const auto &[Id, By] : Result.Replaced) Found.erase(Id);

	// What others need is there, also where the player doesn't want it, and so are the screen, without which there is no map, and what answers the client.
	const auto Keep = [&](std::string_view Id) {
		if (!HasOwn(Id) || Result.Replaced.contains(Id) || Found.contains(std::string(Id))) return;
		Found.emplace(Id, MakeModule(std::string(Id), false, false));
		Result.Notes.insert_or_assign(std::string(Id), TModuleNote{"the client's own runs: the game needs it"});
	};
	Keep(ScreenModule);
	Keep(StartModule);
	for (const TDialogKind &Kind : DialogKinds) Keep(Kind.Module);
	for (bool IsDone = false; !std::exchange(IsDone, true);) {
		std::vector<std::string> Missing;
		for (const auto &[Id, Module] : Found)
			for (const std::string &Need : Module.Package.Needs)
				if (!Result.Replaced.contains(Need) && !Found.contains(Need) && HasOwn(Need)) Missing.push_back(Need);
		for (const std::string &Id : Missing) {
			if (!Found.emplace(Id, MakeModule(Id, false, false)).second) continue;
			Result.Notes.insert_or_assign(Id, TModuleNote{"the client's own runs: others need it"});
			IsDone = false;
		}
	}

	std::vector<TPackage> Packages;
	for (const auto &[Id, Module] : Found) Packages.push_back(Module.Package);
	TOrder Order(Packages);
	const bool IsFine = Order.Make();
	if (!IsFine) Order.Ids.clear();
	for (const std::string &Id : Order.Ids) Result.Modules.push_back(std::move(Found.find(Id)->second));
	if (IsFine) return Result;
	for (auto &[Id, Module] : Found) Result.Modules.push_back(std::move(Module)); // Blame looks into them
	return Fail(std::move(Order.Guilty), std::move(Order.Problem));
}

// The client's copy takes its place, or nothing. IsNews: the player hears of it.
void TModuleShelf::Refuse(const std::string &Id, const TModuleFault &Fault, bool IsNews, std::vector<TLine> &Lines)
{
	const bool IsOut = !HasOwn(Id);
	const std::string_view What = !IsOut ? "the client's own runs" : Why == TWhy::Failed ? "switched off"
																						 : "did not start";
	std::string Note = std::format("{}: {}", What, Within(Id, Fault.Text));
	if (IsNews) Lines.push_back({Id, Note, Fault.Stack});
	Refused.insert_or_assign(Id, TRefusal{IsOut, std::move(Note), FilesIn(Seen, Id)});
}

TModuleShelf::TAnswer TModuleShelf::Blame(const TModuleFault &Fault, const TModulePlan &Plan, bool HasRunning, std::vector<TLine> &Lines)
{
	// The changed ones may be at fault: each of them loses its place once at most, so this ends.
	std::vector<std::string> Changed;
	for (const std::string &Id : Ids()) {
		if (Refused.contains(Id) || OwnOnly || !HasFolder) continue;
		const TModule *Module = Plan.Find(Id);
		const auto State = States.find(Id);
		// In a plan that isn't finished not all of them stand.
		const bool IsNamed = std::ranges::contains(Fault.Modules, Id) && (State == States.end() || State->second != TModuleState::Own);
		if (IsNamed || (Module != nullptr && Module->IsChanged)) Changed.push_back(Id);
	}
	std::vector<std::string> Guilty;
	const auto Add = [&](std::string_view Id) {
		if (std::ranges::contains(Changed, Id)) Guilty.emplace_back(Id);
	};
	for (const std::string &Id : Fault.Modules) Add(Id);
	if (Guilty.empty()) Add(std::string_view(Fault.Text).substr(0, (std::min)(Fault.Text.find('/'), Fault.Text.size())));
	if (Guilty.empty()) Add(Fault.Owner);
	if (Guilty.empty()) Guilty = Changed;
	if (Why == TWhy::Saved) {
		// Those that were refused before, and are as they were then, get out of the others' way first.
		bool IsAgain = false;
		for (const std::string &Id : Guilty) {
			const auto Old = Before.find(Id);
			if (Old == Before.end() || Old->second.Files != FilesIn(Seen, Id)) continue;
			Refused.insert_or_assign(Id, Old->second);
			IsAgain = true;
		}
		if (IsAgain) return TAnswer::Again;
	}
	const auto RunsNow = [this](const std::string &Id) {
		const TModule *Module = Accepted.Find(Id);
		return Module != nullptr && Module->IsInFolder;
	};
	const bool Keeps = HasRunning && Why != TWhy::Failed && (Guilty.empty() || (Why == TWhy::Saved && std::ranges::any_of(Guilty, RunsNow)));
	if (!Keeps) {
		if (Guilty.empty()) return TAnswer::Nothing;
		for (const std::string &Id : Guilty) Refuse(Id, Fault, true, Lines);
		return TAnswer::Again;
	}
	// What was saved last isn't what runs. All that were saved say so, and the player hears it of those at fault.
	NotTaken.clear();
	const bool IsAnyNew = std::ranges::any_of(Guilty, [this](const std::string &Id) { return HasNewFiles(Id); });
	for (const std::string &Id : Ids()) {
		const bool IsGuilty = std::ranges::contains(Guilty, Id) && (HasNewFiles(Id) || !IsAnyNew);
		if (!IsGuilty && (!HasNewFiles(Id) || Off.contains(Id))) continue;
		std::string Text = Within(Id, Fault.Text);
		if (IsGuilty) Lines.push_back({Id, std::format("{}: {}", RunsNow(Id) ? "runs, but not as saved last" : "did not start", Text), Fault.Stack});
		NotTaken.emplace(Id, std::move(Text));
	}
	if (Lines.empty()) Lines.push_back({"modules", std::format("the last change did not start: {}", Fault.Text), Fault.Stack});
	Refused = std::move(Before);
	return TAnswer::KeepOld;
}

void TModuleShelf::Accept(TModulePlan Plan)
{
	TStamps Files = Seen;
	Taken = std::move(Files);
	NotTaken.clear();
	Unrestored.clear();
	Accepted = std::move(Plan);
	Ended.clear();
	HasFailed = false;
	IsRunning = true;
}

void TModuleShelf::End(std::string Reason)
{
	Accepted = {};
	NotTaken.clear();
	Ended = std::move(Reason);
	HasFailed = true;
	IsRunning = false;
}

// ---- While they run ----

bool TModuleShelf::LeaveOut(const std::string &Id, const std::string &Text, std::vector<TLine> &Lines)
{
	const auto Needs = [&](const TModule &Module) {
		return std::ranges::any_of(Module.Package.Needs, [&](const std::string &Need) {
			const auto Other = Accepted.Replaced.find(Need);
			return (Other == Accepted.Replaced.end() ? Need : Other->second) == Id;
		});
	};
	if (IsAlwaysNeeded(Id) || std::ranges::any_of(Accepted.Modules, Needs)) return false;
	std::string Note = "switched off: " + Within(Id, Text);
	Lines.push_back({Id, Note, {}});
	Refused.insert_or_assign(Id, TRefusal{true, std::move(Note), FilesIn(Seen, Id)});
	return true;
}

std::vector<std::string> TModuleShelf::HaveNewStyles() const
{
	std::vector<std::string> Result;
	for (const TModule &Module : Accepted.Modules)
		if (Module.IsInFolder && HasNewFiles(Module.Id)) Result.push_back(Module.Id);
	return Result;
}

void TModuleShelf::Restyled(const std::vector<std::string> &Problems, std::vector<TLine> &Lines)
{
	for (const TModule &Module : Accepted.Modules) {
		if (!Module.IsInFolder || !HasNewFiles(Module.Id)) continue;
		const auto Its = std::ranges::find_if(Problems, [&](const std::string &Problem) { return Problem.starts_with(Module.Id + "/"); });
		if (Its != Problems.end()) {
			NotTaken.insert_or_assign(Module.Id, Within(Module.Id, *Its));
		} else if (Problems.empty() && IsStyleChange(FilesIn(Taken, Module.Id), FilesIn(Seen, Module.Id))) {
			NotTaken.erase(Module.Id);
			Taken.insert_or_assign(Module.Id, FilesIn(Seen, Module.Id));
			for (TModule &Old : Accepted.Modules)
				if (Old.Id == Module.Id) Old.IsChanged = true;
		}
	}
	for (const std::string &Problem : Problems) {
		const std::string Id = Problem.substr(0, (std::min)(Problem.find('/'), Problem.size()));
		const bool IsKnown = Accepted.Find(Id) != nullptr;
		Lines.push_back({IsKnown ? Id : "modules", std::format("runs, but not as saved last: {}", IsKnown ? Within(Id, Problem) : Problem), {}});
	}
}

std::string TModuleShelf::Restore(const std::string &Id)
{
	if (OwnOnly) return "this client runs its own modules only";
	std::string Problem = RestoreModule(Folder, Id, Own);
	if (!Problem.empty()) {
		Unrestored.insert_or_assign(Id, Problem);
		return Problem;
	}
	Unrestored.erase(Id);
	Unwritable.erase(Id);
	Refused.erase(Id);
	return {};
}

std::vector<TModuleShelf::TShown> TModuleShelf::List() const
{
	std::vector<TShown> Result;
	for (const std::string &Id : Ids()) {
		TShown Shown;
		Shown.IsOwn = HasOwn(Id);
		if (!Shown.IsOwn && !Seen.contains(Id)) continue;
		const TModule *Running = Accepted.Find(Id);
		const TModuleState State = OwnOnly || !Shown.IsOwn ? TModuleState::Own : StateNow(Id);
		const bool IsOutdated = State == TModuleState::Outdated, IsChanged = State == TModuleState::Changed || IsOutdated;
		Shown.CanRestore = IsChanged || State == TModuleState::Removed;
		std::error_code Error;
		const bool IsNoModule = !Shown.IsOwn && !IsModuleThere(Id) && fs::exists(Folder / FromUtf8(Id), Error); // some folder of the player's
		Shown.IsAbsent = Running == nullptr && (State == TModuleState::Removed || IsNoModule);
		Shown.IsOn = !Off.contains(Id);
		Shown.Package = Running != nullptr ? Running->Package : MakeModule(Id, !OwnOnly && (!Shown.IsOwn || State == TModuleState::Own || IsChanged), false).Package;
		const auto Note = Accepted.Notes.find(Id);
		const auto Wrong = NotTaken.find(Id);
		if (Shown.IsAbsent) {
			Shown.State = Shown.IsOwn ? "removed by you" : Shown.Package.Problem;
		} else if (Running == nullptr && !Shown.IsOn) {
			Shown.State = "off"; // also where the choice waits: it didn't run before
		} else if (Waiting.contains(Id)) {
			Shown.State = std::format("{}: your choice waits until the folder modules can be read", Running != nullptr ? "still runs" : "still off");
		} else if (Wrong != NotTaken.end()) {
			const std::string_view What = Running == nullptr ? "did not start" : Running->IsInFolder ? "runs, but not as saved last"
																									 : "the client's own runs";
			Shown.State = std::format("{}: {}", What, Wrong->second);
			Shown.IsError = true;
		} else if (Note != Accepted.Notes.end()) {
			Shown.State = Note->second.Text;
			Shown.IsError = Note->second.IsError && Shown.IsOn;
		} else if (Running != nullptr) {
			Shown.State = IsOutdated ? "changed by you; \"Restore\" brings the newer one" : "runs";
		} else {
			Shown.State = Ended.empty() ? "waits to start" : Ended;
			Shown.IsError = !Ended.empty() && HasFailed;
		}
		if (const auto Problem = Unrestored.find(Id); Problem != Unrestored.end()) Shown.State = std::format("not restored: {}; {}", Problem->second, Shown.State);
		if (Shown.IsError)
			Shown.Remark = "error";
		else if (State == TModuleState::Removed)
			Shown.Remark = "removed by you";
		else if (IsChanged)
			Shown.Remark = IsOutdated ? "changed, newer one here" : "changed by you";
		else if (Shown.IsOwn)
			Shown.Remark = "client's";
		else
			Shown.Remark = IsNoModule ? "no module" : "yours";
		Result.push_back(std::move(Shown));
	}
	return Result;
}

bool TModuleShelf::IsFolderLocked() const
{
	std::error_code Error;
	return !OwnOnly && !HasFolder && (fs::exists(Folder, Error) || Error);
}

// ---- One set ----

TModuleSet::TModuleSet(TDeepStack DeepStack, std::unique_ptr<ui::IScreen> InScreen, const TModulePlan &Plan)
	: Replaced(Plan.Replaced), Screen(std::move(InScreen)), Machine({TLimits().CallMs, TLimits().LoadMs, MaxMemory}, DeepStack)
{
	for (const TModule &Module : Plan.Modules) Members.push_back({Module.Id, Module.Package.Needs, nullptr, {}});
}

std::string TModuleSet::FileName(std::string_view Id, std::string_view Name) { return std::format("{}/{}", Id, Name); }

TModuleSet::TMember *TModuleSet::MemberOf(std::string_view Source)
{
	const auto Found = std::ranges::find(Members, Source.substr(1, Source.find('/') - 1), &TMember::Id);
	return Found == Members.end() ? nullptr : &*Found;
}

TModuleSet::TMember *TModuleSet::Asking(lua_State *L, bool IsForCaller)
{
	const TMember *Asker = nullptr;
	lua_Debug Info;
	for (int Level = 0; lua_getinfo(L, Level, "s", &Info) != 0; ++Level) {
		if (Info.source == std::string_view("=[C]")) continue;
		TMember *const Its = MemberOf(Info.source);
		if (Its == nullptr || !IsForCaller || (Asker != nullptr && Its != Asker)) return Its;
		Asker = Its;
	}
	return nullptr;
}

TModuleSet::TMember *TModuleSet::OwnerOf(lua_State *L, int Index)
{
	lua_Debug Info;
	lua_pushvalue(L, Index);
	const bool IsThere = lua_getinfo(L, -1, "s", &Info) != 0;
	lua_pop(L, 1);
	return IsThere ? MemberOf(Info.source) : nullptr;
}

std::string TModuleSet::Push(lua_State *L, std::string_view Id)
{
	const TMember *const Asker = Asking(L);
	if (Asker == nullptr) return "only a file's own code can ask for another module";
	if (!std::ranges::contains(Asker->Needs, Id)) return std::format("\"{}\" must stand in \"needs\" of module.json", Id.substr(0, 40));
	const auto Other = Replaced.find(Id);
	const auto Its = std::ranges::find(Members, Other == Replaced.end() ? Id : std::string_view(Other->second), &TMember::Id);
	if (Its == Members.end() || !Its->Value) return std::format("\"{}\" hasn't started", Id); // the order is there so that this can't be
	lua_getref(L, *Its->Value);
	return {};
}

} // namespace patella::mods
