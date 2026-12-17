#include "repository.hxx"

#include "callbacks.hxx"
#include "js-data.hxx"

struct AddSubmoduleOptions {
	[[= s::boolean().defaultTo(true)]] bool gitlink;
	[[= s::function().optional()]] std::optional<Function> onCredentials;
	[[= s::function().optional()]] std::optional<Function> onProgress;
	[[= s::function().optional()]] std::optional<Function> onSidebandProgress;
};

struct InitSubmoduleOptions {
	[[= s::boolean().defaultTo(false)]] bool overwrite;
};

struct UpdateSubmoduleOptions {
	[[= s::boolean().defaultTo(false)]] bool init;
	[[= s::function().optional()]] std::optional<Function> onCredentials;
	[[= s::function().optional()]] std::optional<Function> onProgress;
	[[= s::function().optional()]] std::optional<Function> onSidebandProgress;
};

/** A submodule copied out of libgit2, so it can cross threads. */
struct SubmoduleData {
	std::string name;
	std::string path;
	std::optional<std::string> url;
	std::optional<std::string> branch;
	std::optional<git_oid> headId;
	std::optional<git_oid> indexId;
	std::optional<git_oid> workdirId;
	unsigned int status = 0;
};

struct SubmoduleStatusName {
	std::string_view name;
	git_submodule_status_t flag;
};

static constexpr SubmoduleStatusName SubmoduleStatuses[] = {
	{"in-head", GIT_SUBMODULE_STATUS_IN_HEAD},
	{"in-index", GIT_SUBMODULE_STATUS_IN_INDEX},
	{"in-config", GIT_SUBMODULE_STATUS_IN_CONFIG},
	{"in-workdir", GIT_SUBMODULE_STATUS_IN_WD},
	{"index-added", GIT_SUBMODULE_STATUS_INDEX_ADDED},
	{"index-deleted", GIT_SUBMODULE_STATUS_INDEX_DELETED},
	{"index-modified", GIT_SUBMODULE_STATUS_INDEX_MODIFIED},
	{"workdir-uninitialized", GIT_SUBMODULE_STATUS_WD_UNINITIALIZED},
	{"workdir-added", GIT_SUBMODULE_STATUS_WD_ADDED},
	{"workdir-deleted", GIT_SUBMODULE_STATUS_WD_DELETED},
	{"workdir-modified", GIT_SUBMODULE_STATUS_WD_MODIFIED},
	{"workdir-index-modified", GIT_SUBMODULE_STATUS_WD_INDEX_MODIFIED},
	{"workdir-workdir-modified", GIT_SUBMODULE_STATUS_WD_WD_MODIFIED},
	{"workdir-untracked", GIT_SUBMODULE_STATUS_WD_UNTRACKED},
};

static std::optional<std::string> optionalString(const char *value) {
	return value ? std::optional<std::string>(value) : std::nullopt;
}

static std::optional<git_oid> optionalOid(const git_oid *value) {
	return value ? std::optional<git_oid>(*value) : std::nullopt;
}

static int collectSubmodule(git_repository *repository, git_submodule *submodule, SubmoduleData &data) {
	data.name = git_submodule_name(submodule);
	data.path = git_submodule_path(submodule);
	data.url = optionalString(git_submodule_url(submodule));
	data.branch = optionalString(git_submodule_branch(submodule));
	data.headId = optionalOid(git_submodule_head_id(submodule));
	data.indexId = optionalOid(git_submodule_index_id(submodule));
	data.workdirId = optionalOid(git_submodule_wd_id(submodule));

	return git_submodule_status(&data.status, repository, data.name.c_str(), GIT_SUBMODULE_IGNORE_UNSPECIFIED);
}

static Value fromOptionalOid(const Env &env, const std::optional<git_oid> &id) {
	return id ? fromOid(env, &*id) : env.Null();
}

static Object fromSubmodule(const Env &env, const SubmoduleData &data) {
	Object result = Object::New(env);

	result.Set("name", data.name);
	result.Set("path", data.path);
	result.Set("url", data.url ? Value(String::New(env, *data.url)) : env.Null());
	result.Set("branch", data.branch ? Value(String::New(env, *data.branch)) : env.Null());
	result.Set("headId", fromOptionalOid(env, data.headId));
	result.Set("indexId", fromOptionalOid(env, data.indexId));
	result.Set("workdirId", fromOptionalOid(env, data.workdirId));

	Array status = Array::New(env);

	for (const auto &entry : SubmoduleStatuses) {
		if (data.status & entry.flag)
			status.Set(status.Length(), String::New(env, std::string(entry.name)));
	}

	result.Set("status", status);

	return result;
}

static handle::Submodule lookupSubmodule(const Env &env, git_repository *repository, const std::string &name) {
	handle::Submodule submodule;
	check(env, git_submodule_lookup(std::out_ptr(submodule), repository, name.c_str()));
	return submodule;
}

static Object describeSubmodule(const Env &env, git_repository *repository, git_submodule *submodule) {
	SubmoduleData data;
	check(env, collectSubmodule(repository, submodule, data));
	return fromSubmodule(env, data);
}

static int collectSubmoduleName(git_submodule *, const char *name, void *payload) {
	static_cast<std::vector<std::string> *>(payload)->emplace_back(name);
	return 0;
}

Value Repository::submodules(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::vector<std::string> names;
	check(env, git_submodule_foreach(repository, collectSubmoduleName, &names));

	Array result = Array::New(env, names.size());

	for (std::size_t i = 0; i < names.size(); i++)
		result.Set(i, describeSubmodule(env, repository, lookupSubmodule(env, repository, names[i]).get()));

	return result;
}

Value Repository::getSubmodule(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string name = s::argument(info, 0, "name", s::string());

	handle::Submodule submodule;
	int result = git_submodule_lookup(std::out_ptr(submodule), repository, name.c_str());

	if (result == GIT_ENOTFOUND)
		return env.Null();

	check(env, result);
	return describeSubmodule(env, repository, submodule.get());
}

Value Repository::addSubmodule(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	return settle(env, [&] {
		std::string url = s::argument(info, 0, "url", s::string());
		std::string path = s::argument(info, 1, "path", s::string());
		AddSubmoduleOptions options = s::argument(info, 2, s::object<AddSubmoduleOptions>().orEmpty());

		auto callbacks = std::make_unique<RemoteCallbacks>(env, options);
		RemoteCallbacks *bridge = callbacks.get();
		auto added = std::make_shared<SubmoduleData>();

		return GitTask::start(
			env,
			[location = location(env), url, path, gitlink = options.gitlink, bridge, added] {
				handle::Repository repository;
				int result = location.open(repository);

				handle::Submodule submodule;

				if (result >= 0)
					result = git_submodule_add_setup(
						std::out_ptr(submodule), repository.get(), url.c_str(), path.c_str(), gitlink
					);

				if (result < 0)
					return result;

				git_submodule_update_options update = GIT_SUBMODULE_UPDATE_OPTIONS_INIT;
				bridge->apply(update.fetch_opts.callbacks);

				handle::Repository cloned;
				result = git_submodule_clone(std::out_ptr(cloned), submodule.get(), &update);

				if (result >= 0)
					result = git_submodule_add_finalize(submodule.get());

				if (result >= 0)
					result = git_submodule_reload(submodule.get(), 1);

				if (result >= 0)
					result = collectSubmodule(repository.get(), submodule.get(), *added);

				return result;
			},
			[added](const Napi::Env &env) -> Napi::Value { return fromSubmodule(env, *added); },
			std::move(callbacks)
		);
	});
}

Value Repository::initSubmodule(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());
	InitSubmoduleOptions options = s::argument(info, 1, s::object<InitSubmoduleOptions>().orEmpty());

	handle::Submodule submodule = lookupSubmodule(env, get(env), name);
	check(env, git_submodule_init(submodule.get(), options.overwrite));

	return env.Undefined();
}

Value Repository::syncSubmodule(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());

	handle::Submodule submodule = lookupSubmodule(env, get(env), name);
	check(env, git_submodule_sync(submodule.get()));

	return env.Undefined();
}

Value Repository::updateSubmodule(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	return settle(env, [&] {
		std::string name = s::argument(info, 0, "name", s::string());
		UpdateSubmoduleOptions options = s::argument(info, 1, s::object<UpdateSubmoduleOptions>().orEmpty());

		auto callbacks = std::make_unique<RemoteCallbacks>(env, options);
		RemoteCallbacks *bridge = callbacks.get();

		return GitTask::start(
			env,
			[location = location(env), name, init = options.init, bridge] {
				handle::Repository repository;
				int result = location.open(repository);

				handle::Submodule submodule;

				if (result >= 0)
					result = git_submodule_lookup(std::out_ptr(submodule), repository.get(), name.c_str());

				if (result < 0)
					return result;

				git_submodule_update_options update = GIT_SUBMODULE_UPDATE_OPTIONS_INIT;
				bridge->apply(update.fetch_opts.callbacks);

				return git_submodule_update(submodule.get(), init, &update);
			},
			[](const Napi::Env &env) -> Napi::Value { return env.Undefined(); },
			std::move(callbacks)
		);
	});
}

Value Repository::openSubmodule(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());

	handle::Submodule submodule = lookupSubmodule(env, get(env), name);

	handle::Repository opened;
	check(env, git_submodule_open(std::out_ptr(opened), submodule.get()));

	return wrap(env, std::move(opened));
}
