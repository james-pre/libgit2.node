#pragma once

#include "common.hxx"

/** Calls the JS callbacks of fetch, push and clone options from libgit2's remote callbacks. */
class RemoteCallbacks {
  public:
	template <typename Options>
	RemoteCallbacks(const Env &env, const Options &options)
		: env(env), onCredentials(options.onCredentials), onProgress(options.onProgress),
		  onSidebandProgress(options.onSidebandProgress) {
	}

	RemoteCallbacks(const RemoteCallbacks &) = delete;
	RemoteCallbacks &operator=(const RemoteCallbacks &) = delete;

	void apply(git_remote_callbacks &callbacks);

	/** Rethrows what a callback threw, then checks `result`, then throws if the remote rejected a reference. */
	void check(int result);

  private:
	Env env;
	std::optional<Function> onCredentials;
	std::optional<Function> onProgress;
	std::optional<Function> onSidebandProgress;
	std::optional<Error> error;
	std::vector<std::string> rejections;

	template <typename Callback> int guard(Callback &&callback);

	int createCredential(git_credential **out, const char *url, const char *username, unsigned int allowed);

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
};
