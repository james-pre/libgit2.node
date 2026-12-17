#pragma once

#include "callbacks.hxx"

#include <functional>

/** Where to reopen a repository on another thread, since libgit2 handles cannot be shared between threads. */
struct RepositoryLocation {
	std::string path;
	unsigned int flags;

	int open(handle::Repository &repository) const;
};

/** Runs libgit2 work on the libuv thread pool and settles a promise with the result on the JS thread. */
class GitTask final : public AsyncWorker {
  public:
	/** Runs on the thread pool, returning a libgit2 result. */
	using Run = std::function<int()>;

	/** Runs on the JS thread after `Run` succeeds, producing the value the promise resolves with. */
	using Resolve = std::function<Napi::Value(const Napi::Env &)>;

	static Promise start(
		const Napi::Env &env,
		Run run,
		Resolve resolve,
		std::unique_ptr<RemoteCallbacks> callbacks = nullptr
	);

	~GitTask() override;

  private:
	GitTask(const Napi::Env &env, Run run, Resolve resolve, std::unique_ptr<RemoteCallbacks> callbacks);

	void Execute() override;
	void OnOK() override;
	void OnError(const Error &error) override;

	Promise::Deferred deferred;
	Run run;
	Resolve resolve;
	std::unique_ptr<RemoteCallbacks> callbacks;
	std::optional<GitFailure> failure;
};

/** Calls `body`, turning anything it throws into a rejected promise. */
template <typename Body> Napi::Value settle(const Napi::Env &env, Body &&body) {
	try {
		return body();
	} catch (const Error &error) {
		Promise::Deferred deferred = Promise::Deferred::New(env);
		deferred.Reject(error.Value());
		return deferred.Promise();
	}
}
