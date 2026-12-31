#include "settings/PasswordKeeper.h"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace patella::settings {

namespace {

// Its letters, too, and not only its length.
void Wipe(std::string &Its) noexcept
{
	volatile char *Letter = Its.data();
	for (std::size_t Left = Its.capacity(); Left > 0; --Left) *Letter++ = 0;
	Its.clear();
}

enum class TKind : unsigned char { Save,
	Load,
	Forget,
	ForgetAll };

struct TJob {
	TKind Kind;
	TPasswordKeeper::TPlace Place;
	std::string Password;
	TPasswordKeeper::TThenPassword Then;
	TPasswordKeeper::TAnswer Answer = TPasswordKeeper::TAnswer::Failed;
};

TPasswordKeeper::TThenPassword WithoutPassword(TPasswordKeeper::TThen Then)
{
	if (!Then) return {};
	return [Its = std::move(Then)](TPasswordKeeper::TAnswer Answer, const std::string &) { Its(Answer); };
}

} // namespace

struct TPasswordKeeper::TShared {
	explicit TShared(platform::IPasswordStore &Its) : Store(Its) {}

	platform::IPasswordStore &Store;
	std::mutex Lock;
	std::condition_variable News;
	std::deque<TJob> Waiting;
	std::vector<TJob> Answered;
	int Writes = 0; // that are waiting or being done
	bool HasThread = false, IsOver = false;

	// The thread is there from the first job on, and holds what it needs: it may still wait for the user when the program ends.
	static void Add(const std::shared_ptr<TShared> &Its, TJob Job)
	{
		const std::scoped_lock Now(Its->Lock);
		if (Job.Kind != TKind::Load) ++Its->Writes;
		Its->Waiting.push_back(std::move(Job));
		if (!Its->HasThread) {
			std::thread([Its] { Its->Work(); }).detach();
			Its->HasThread = true;
		}
		Its->News.notify_all();
	}

	void Work()
	{
		std::unique_lock Now(Lock);
		while (true) {
			News.wait(Now, [this] { return IsOver || !Waiting.empty(); });
			if (IsOver) return;
			TJob Job = std::move(Waiting.front());
			Waiting.pop_front();
			Now.unlock();
			try {
				switch (Job.Kind) {
				case TKind::Save: Job.Answer = Store.Save(Job.Place, Job.Password); break;
				case TKind::Load: Job.Answer = Store.Load(Job.Place, Job.Password); break;
				case TKind::Forget: Job.Answer = Store.Forget(Job.Place); break;
				case TKind::ForgetAll: Job.Answer = Store.ForgetAll(); break;
				}
			} catch (...) { // std::bad_alloc
				Job.Answer = TAnswer::Failed;
			}
			if (Job.Kind != TKind::Load) Wipe(Job.Password);
			Now.lock();
			if (Job.Kind != TKind::Load) --Writes;
			Answered.push_back(std::move(Job));
			News.notify_all();
		}
	}
};

TPasswordKeeper::TPasswordKeeper(platform::IPasswordStore &Store) : Shared(std::make_shared<TShared>(Store)) {}

TPasswordKeeper::~TPasswordKeeper()
{
	const std::scoped_lock Now(Shared->Lock);
	Shared->IsOver = true;
	Shared->News.notify_all();
}

void TPasswordKeeper::Save(TPlace Place, std::string Password, TThen Then) { TShared::Add(Shared, {TKind::Save, std::move(Place), std::move(Password), WithoutPassword(std::move(Then))}); }

void TPasswordKeeper::Load(TPlace Place, TThenPassword Then) { TShared::Add(Shared, {TKind::Load, std::move(Place), {}, std::move(Then)}); }

void TPasswordKeeper::Forget(TPlace Place, TThen Then) { TShared::Add(Shared, {TKind::Forget, std::move(Place), {}, WithoutPassword(std::move(Then))}); }

void TPasswordKeeper::ForgetAll(TThen Then) { TShared::Add(Shared, {TKind::ForgetAll, {}, {}, WithoutPassword(std::move(Then))}); }

void TPasswordKeeper::Poll()
{
	std::vector<TJob> Its;
	{
		const std::scoped_lock Now(Shared->Lock);
		Its.swap(Shared->Answered);
	}
	for (TJob &Job : Its) { // without the lock: it may ask for more
		if (Job.Then) Job.Then(Job.Answer, Job.Password);
		Wipe(Job.Password);
	}
}

void TPasswordKeeper::Finish(std::chrono::milliseconds Most)
{
	{
		std::unique_lock Now(Shared->Lock);
		Shared->News.wait_for(Now, Most, [this] { return Shared->Writes == 0; });
	}
	Poll();
}

} // namespace patella::settings
