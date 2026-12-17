#include "repository.hxx"

#include "callbacks.hxx"
#include "js-data.hxx"

struct OpenOptions {
	[[= s::boolean().defaultTo(false)]] bool search;
	[[= s::boolean().defaultTo(false)]] bool bare;
};

struct InitOptions {
	[[= s::boolean().defaultTo(false)]] bool bare;
	[[= s::string().optional()]] std::optional<std::string> initialHead;
};

struct CloneOptions {
	[[= s::boolean().defaultTo(false)]] bool bare;
	[[= s::string().optional()]] std::optional<std::string> branch;
	[[= CountSchema.optional()]] std::optional<unsigned int> depth;
	[[= s::function().optional()]] std::optional<Function> onCredentials;
	[[= s::function().optional()]] std::optional<Function> onProgress;
	[[= s::function().optional()]] std::optional<Function> onSidebandProgress;
};

void Repository::Init(const Napi::Env &env, Object &exports) {
	Function function = DefineClass(
		env,
		"Repository",
		{
			StaticMethod("init", &Repository::initialize),
			StaticMethod("clone", &Repository::clone),
			StaticMethod("discover", &Repository::discover),

			InstanceAccessor("path", &Repository::getPath, nullptr),
			InstanceAccessor("workdir", &Repository::getWorkdir, nullptr),
			InstanceAccessor("isBare", &Repository::getIsBare, nullptr),
			InstanceAccessor("isEmpty", &Repository::getIsEmpty, nullptr),
			InstanceAccessor("isHeadDetached", &Repository::getIsHeadDetached, nullptr),
			InstanceAccessor("isHeadUnborn", &Repository::getIsHeadUnborn, nullptr),
			InstanceAccessor("state", &Repository::getState, nullptr),
			InstanceAccessor("isWorktree", &Repository::getIsWorktree, nullptr),
			InstanceMethod("close", &Repository::close),

			InstanceMethod("revparse", &Repository::revparse),
			InstanceMethod("getCommit", &Repository::getCommit),
			InstanceMethod("log", &Repository::log),
			InstanceMethod("isAncestor", &Repository::isAncestor),
			InstanceMethod("getTree", &Repository::getTree),
			InstanceMethod("readBlob", &Repository::readBlob),

			InstanceMethod("head", &Repository::head),
			InstanceMethod("getReference", &Repository::getReference),
			InstanceMethod("references", &Repository::references),
			InstanceMethod("setReference", &Repository::setReference),
			InstanceMethod("deleteReference", &Repository::deleteReference),
			InstanceMethod("branches", &Repository::branches),
			InstanceMethod("createBranch", &Repository::createBranch),
			InstanceMethod("deleteBranch", &Repository::deleteBranch),
			InstanceMethod("renameBranch", &Repository::renameBranch),
			InstanceMethod("setUpstream", &Repository::setUpstream),
			InstanceMethod("tags", &Repository::tags),
			InstanceMethod("createTag", &Repository::createTag),
			InstanceMethod("deleteTag", &Repository::deleteTag),

			InstanceMethod("status", &Repository::status),
			InstanceMethod("add", &Repository::add),
			InstanceMethod("unstage", &Repository::unstage),
			InstanceMethod("commit", &Repository::commit),
			InstanceMethod("checkout", &Repository::checkout),
			InstanceMethod("reset", &Repository::reset),
			InstanceMethod("merge", &Repository::merge),
			InstanceMethod("diff", &Repository::diff),

			InstanceMethod("remotes", &Repository::remotes),
			InstanceMethod("getRemote", &Repository::getRemote),
			InstanceMethod("createRemote", &Repository::createRemote),
			InstanceMethod("deleteRemote", &Repository::deleteRemote),
			InstanceMethod("setRemoteUrl", &Repository::setRemoteUrl),
			InstanceMethod("fetch", &Repository::fetch),
			InstanceMethod("push", &Repository::push),

			InstanceMethod("getConfig", &Repository::getConfig),
			InstanceMethod("setConfig", &Repository::setConfig),
			InstanceMethod("deleteConfig", &Repository::deleteConfig),
			InstanceMethod("defaultSignature", &Repository::defaultSignature),

			InstanceMethod("stash", &Repository::stash),
			InstanceMethod("stashes", &Repository::stashes),
			InstanceMethod("applyStash", &Repository::applyStash),
			InstanceMethod("popStash", &Repository::popStash),
			InstanceMethod("dropStash", &Repository::dropStash),

			InstanceMethod("blame", &Repository::blame),

			InstanceMethod("rebase", &Repository::rebase),
			InstanceMethod("continueRebase", &Repository::continueRebase),
			InstanceMethod("abortRebase", &Repository::abortRebase),
			InstanceMethod("cherryPick", &Repository::cherryPick),

			InstanceMethod("submodules", &Repository::submodules),
			InstanceMethod("getSubmodule", &Repository::getSubmodule),
			InstanceMethod("addSubmodule", &Repository::addSubmodule),
			InstanceMethod("initSubmodule", &Repository::initSubmodule),
			InstanceMethod("syncSubmodule", &Repository::syncSubmodule),
			InstanceMethod("updateSubmodule", &Repository::updateSubmodule),
			InstanceMethod("openSubmodule", &Repository::openSubmodule),

			InstanceMethod("worktrees", &Repository::worktrees),
			InstanceMethod("getWorktree", &Repository::getWorktree),
			InstanceMethod("addWorktree", &Repository::addWorktree),
			InstanceMethod("lockWorktree", &Repository::lockWorktree),
			InstanceMethod("unlockWorktree", &Repository::unlockWorktree),
			InstanceMethod("pruneWorktree", &Repository::pruneWorktree),
			InstanceMethod("openWorktree", &Repository::openWorktree),
		}
	);

	env.SetInstanceData(new FunctionReference(Persistent(function)));

	exports.Set("Repository", function);
}

Object Repository::wrap(const Napi::Env &env, handle::Repository repository) {
	FunctionReference *constructor = env.GetInstanceData<FunctionReference>();
	return constructor->New({External<git_repository>::New(env, repository.release())});
}

Repository::Repository(const CallbackInfo &info) : ObjectWrap<Repository>(info) {
	Napi::Env env = info.Env();

	if (info[0].IsExternal()) {
		repository.reset(info[0].As<External<git_repository>>().Data());
		return;
	}

	std::string path = s::argument(info, 0, "path", s::string());
	OpenOptions options = s::argument(info, 1, s::object<OpenOptions>().orEmpty());

	unsigned int flags = 0;

	if (!options.search)
		flags |= GIT_REPOSITORY_OPEN_NO_SEARCH;

	if (options.bare)
		flags |= GIT_REPOSITORY_OPEN_BARE;

	openFlags = flags & GIT_REPOSITORY_OPEN_BARE;

	check(env, git_repository_open_ext(std::out_ptr(repository), path.c_str(), flags, nullptr));
}

git_repository *Repository::get(const Napi::Env &env) const {
	if (!repository)
		throw Error::New(env, "Repository is closed");

	return repository.get();
}

RepositoryLocation Repository::location(const Napi::Env &env) const {
	return {git_repository_path(get(env)), openFlags};
}

Value Repository::initialize(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string path = s::argument(info, 0, "path", s::string());
	InitOptions options = s::argument(info, 1, s::object<InitOptions>().orEmpty());

	git_repository_init_options init = GIT_REPOSITORY_INIT_OPTIONS_INIT;
	init.flags |= GIT_REPOSITORY_INIT_MKPATH;

	if (options.bare)
		init.flags |= GIT_REPOSITORY_INIT_BARE;

	if (options.initialHead)
		init.initial_head = options.initialHead->c_str();

	handle::Repository repository;
	check(env, git_repository_init_ext(std::out_ptr(repository), path.c_str(), &init));

	return wrap(env, std::move(repository));
}

Value Repository::clone(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	return settle(env, [&] {
		std::string url = s::argument(info, 0, "url", s::string());
		std::string path = s::argument(info, 1, "path", s::string());
		CloneOptions options = s::argument(info, 2, s::object<CloneOptions>().orEmpty());

		auto callbacks = std::make_unique<RemoteCallbacks>(env, options);
		RemoteCallbacks *bridge = callbacks.get();
		auto cloned = std::make_shared<handle::Repository>();

		return GitTask::start(
			env,
			[url, path, bare = options.bare, branch = options.branch, depth = options.depth, bridge, cloned] {
				git_clone_options clone = GIT_CLONE_OPTIONS_INIT;
				clone.bare = bare;

				if (branch)
					clone.checkout_branch = branch->c_str();

				if (depth)
					clone.fetch_opts.depth = static_cast<int>(*depth);

				bridge->apply(clone.fetch_opts.callbacks);

				return git_clone(std::out_ptr(*cloned), url.c_str(), path.c_str(), &clone);
			},
			[cloned](const Napi::Env &env) -> Napi::Value { return wrap(env, std::move(*cloned)); },
			std::move(callbacks)
		);
	});
}

Value Repository::discover(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string path = s::argument(info, 0, "path", s::string());

	Buf found;
	int result = git_repository_discover(&found.value, path.c_str(), 0, nullptr);

	if (result == GIT_ENOTFOUND)
		return env.Null();

	check(env, result);
	return String::New(env, found.string());
}

Value Repository::getPath(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	return String::New(env, git_repository_path(get(env)));
}

Value Repository::getWorkdir(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	return fromNullableString(env, git_repository_workdir(get(env)));
}

Value Repository::getIsBare(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	return Boolean::New(env, git_repository_is_bare(get(env)) == 1);
}

Value Repository::getIsEmpty(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	int result = git_repository_is_empty(get(env));
	check(env, result);

	return Boolean::New(env, result == 1);
}

Value Repository::getIsHeadDetached(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	int result = git_repository_head_detached(get(env));
	check(env, result);

	return Boolean::New(env, result == 1);
}

Value Repository::getIsHeadUnborn(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	int result = git_repository_head_unborn(get(env));
	check(env, result);

	return Boolean::New(env, result == 1);
}

Value Repository::getState(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	return String::New(env, std::string(repositoryStateName(git_repository_state(get(env)))));
}

Value Repository::getIsWorktree(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	return Boolean::New(env, git_repository_is_worktree(get(env)) == 1);
}

Value Repository::close(const CallbackInfo &info) {
	repository.reset();
	return info.Env().Undefined();
}

Value Repository::getConfig(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());

	handle::Config config;
	check(env, git_repository_config(std::out_ptr(config), get(env)));

	Buf value;
	int result = git_config_get_string_buf(&value.value, config.get(), name.c_str());

	if (result == GIT_ENOTFOUND)
		return env.Null();

	check(env, result);
	return String::New(env, value.string());
}

Value Repository::setConfig(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());
	auto value = s::argument(info, 1, "value", s::variant(s::string(), s::integer(), s::boolean()));

	handle::Config config;
	check(env, git_repository_config(std::out_ptr(config), get(env)));

	if (const std::string *string = std::get_if<std::string>(&value)) {
		check(env, git_config_set_string(config.get(), name.c_str(), string->c_str()));
	} else if (const bool *boolean = std::get_if<bool>(&value)) {
		check(env, git_config_set_bool(config.get(), name.c_str(), *boolean));
	} else {
		check(env, git_config_set_int64(config.get(), name.c_str(), std::get<std::int64_t>(value)));
	}

	return env.Undefined();
}

Value Repository::deleteConfig(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());

	handle::Config config;
	check(env, git_repository_config(std::out_ptr(config), get(env)));

	int result = git_config_delete_entry(config.get(), name.c_str());

	if (result == GIT_ENOTFOUND)
		return Boolean::New(env, false);

	check(env, result);
	return Boolean::New(env, true);
}

Value Repository::defaultSignature(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	handle::Signature signature = ::defaultSignature(env, get(env));

	if (!signature)
		return env.Null();

	return fromSignature(env, signature.get());
}
