#include "common.hxx"
#include "repository.hxx"

static Value Version(const CallbackInfo &args) {
	Env env = args.Env();

	int major, minor, revision;
	check(env, git_libgit2_version(&major, &minor, &revision));

	std::string version = std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(revision);

	if (const char *prerelease = git_libgit2_prerelease(); prerelease && *prerelease)
		version += "-" + std::string(prerelease);

	return String::New(env, version);
}

static Value Features(const CallbackInfo &args) {
	Env env = args.Env();

	int features = git_libgit2_features();

	Array result = Array::New(env);

	if (features & GIT_FEATURE_THREADS)
		result.Set(result.Length(), "threads");
	if (features & GIT_FEATURE_HTTPS)
		result.Set(result.Length(), "https");
	if (features & GIT_FEATURE_SSH)
		result.Set(result.Length(), "ssh");
	if (features & GIT_FEATURE_NSEC)
		result.Set(result.Length(), "nsec");

	return result;
}

Object Init(Env env, Object exports) {
	check(env, git_libgit2_init());

	// Each environment holds one libgit2 init reference until it is torn down.
	env.AddCleanupHook([] { git_libgit2_shutdown(); });

	exports.Set("version", Function::New(env, Version));
	exports.Set("features", Function::New(env, Features));

	Repository::Init(env, exports);

	return exports;
}

NODE_API_MODULE(libgit2, Init)
