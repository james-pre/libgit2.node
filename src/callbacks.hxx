#pragma once

#include "common.hxx"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>

/**
 * Calls the JS callbacks of fetch, push and clone options from libgit2's remote callbacks, which run on a worker
 * thread, by relaying each call to the JS thread.
 */
class RemoteCallbacks {
  public:
	template <typename Options>
	RemoteCallbacks(const Env &env, const Options &options)
		: RemoteCallbacks(env, options.onCredentials, options.onProgress, options.onSidebandProgress) {
	}

	RemoteCallbacks(
		const Env &env,
		const std::optional<Function> &onCredentials,
		const std::optional<Function> &onProgress,
		const std::optional<Function> &onSidebandProgress
	);

	RemoteCallbacks(const RemoteCallbacks &) = delete;
	RemoteCallbacks &operator=(const RemoteCallbacks &) = delete;

	/** Rejects a push before it starts unless each reference in `expectations` is at its expected id on the remote. */
	void expect(Expectations expectations);

	/** Installs the callbacks; called on the worker thread. */
	void apply(git_remote_callbacks &callbacks);

	/** Waits until every queued call has run on the JS thread; called on the worker thread. */
	void flush();

	/** Stops relaying calls; called on the JS thread once the work is done. */
	void release();

	/** Throws what a JS callback threw, if one did. */
	void rethrow();

	/** Throws if any reference was rejected during a push. */
	void checkRejections(const Env &env);

  private:
	/** Lets a worker thread wait until its call has run on the JS thread. */
	struct Completion {
		std::mutex mutex;
		std::condition_variable condition;
		bool done = false;
	};

	struct Rejection {
		std::string reference;
		std::string reason;
	};

	struct Call {
		std::function<void(Napi::Env)> function;
		Completion *completion;
	};

	static void runCall(Napi::Env env, Function, RemoteCallbacks *self, Call *call);

	using Bridge = TypedThreadSafeFunction<RemoteCallbacks, Call, runCall>;

	std::optional<Bridge> bridge;
	FunctionReference onCredentials;
	FunctionReference onProgress;
	FunctionReference onSidebandProgress;

	std::atomic<bool> failed = false;
	std::optional<Reference<Value>> thrown;
	std::optional<GitFailure> credentialFailure;
	Expectations expectations;
	std::vector<Rejection> rejections;

	/** Runs `function` on the JS thread and waits for it, returning false if it could not run. */
	bool callBlocking(std::function<void(Napi::Env)> function);

	/** Queues `function` to run on the JS thread without waiting. */
	void callNonBlocking(std::function<void(Napi::Env)> function);

	/** Runs a JS callback on the JS thread, recording what it throws. */
	void guard(const Napi::Env &env, const std::function<void()> &callback);

	int createCredential(
		const Napi::Env &env,
		git_credential **out,
		const std::string &url,
		const std::optional<std::string> &username,
		unsigned int allowed
	);

	static int credentials(
		git_credential **out,
		const char *url,
		const char *username,
		unsigned int allowed,
		void *payload
	);
	static int transferProgress(const git_indexer_progress *progress, void *payload);
	static int sidebandProgress(const char *text, int length, void *payload);
	static int pushUpdateReference(const char *name, const char *status, void *payload);
	static int pushNegotiation(const git_push_update **updates, std::size_t length, void *payload);
};
