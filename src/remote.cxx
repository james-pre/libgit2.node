#include "repository.hxx"

#include "async.hxx"
#include "callbacks.hxx"
#include "js-data.hxx"

struct SetRemoteUrlOptions {
	[[= s::boolean().defaultTo(false)]] bool push;
};

struct FetchOptions {
	[[= s::array(s::string())]] std::vector<std::string> refspecs = {};
	[[= s::boolean().optional()]] std::optional<bool> prune;
	[[= s::enumeration(
		  s::choice("auto", GIT_REMOTE_DOWNLOAD_TAGS_AUTO),
		  s::choice("all", GIT_REMOTE_DOWNLOAD_TAGS_ALL),
		  s::choice("none", GIT_REMOTE_DOWNLOAD_TAGS_NONE)
	)
			.optional()]] std::optional<git_remote_autotag_option_t>
		tags;
	[[= CountSchema.optional()]] std::optional<unsigned int> depth;
	[[= s::function().optional()]] std::optional<Function> onCredentials;
	[[= s::function().optional()]] std::optional<Function> onProgress;
	[[= s::function().optional()]] std::optional<Function> onSidebandProgress;
};

struct PushOptions {
	[[= s::record(ExpectedIdSchema()).optional()]] std::optional<Expectations> expect;
	[[= s::function().optional()]] std::optional<Function> onCredentials;
	[[= s::function().optional()]] std::optional<Function> onProgress;
	[[= s::function().optional()]] std::optional<Function> onSidebandProgress;
};

static handle::Remote lookupRemote(const Env &env, git_repository *repository, const std::string &name) {
	handle::Remote remote;
	check(env, git_remote_lookup(std::out_ptr(remote), repository, name.c_str()));
	return remote;
}

Value Repository::remotes(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	OwnedStrarray names;
	check(env, git_remote_list(&names.value, repository));

	Array result = Array::New(env, names.value.count);

	for (std::size_t i = 0; i < names.value.count; i++)
		result.Set(i, fromRemote(env, lookupRemote(env, repository, names.value.strings[i]).get()));

	return result;
}

Value Repository::getRemote(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());

	handle::Remote remote;
	int result = git_remote_lookup(std::out_ptr(remote), get(env), name.c_str());

	if (result == GIT_ENOTFOUND)
		return env.Null();

	check(env, result);
	return fromRemote(env, remote.get());
}

Value Repository::createRemote(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());
	std::string url = s::argument(info, 1, "url", s::string());

	handle::Remote remote;
	check(env, git_remote_create(std::out_ptr(remote), get(env), name.c_str(), url.c_str()));

	return fromRemote(env, remote.get());
}

Value Repository::deleteRemote(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());
	check(env, git_remote_delete(get(env), name.c_str()));

	return env.Undefined();
}

Value Repository::setRemoteUrl(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string name = s::argument(info, 0, "name", s::string());
	std::string url = s::argument(info, 1, "url", s::string());
	SetRemoteUrlOptions options = s::argument(info, 2, s::object<SetRemoteUrlOptions>().orEmpty());

	if (options.push)
		check(env, git_remote_set_pushurl(repository, name.c_str(), url.c_str()));
	else
		check(env, git_remote_set_url(repository, name.c_str(), url.c_str()));

	return env.Undefined();
}

Value Repository::fetch(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	return settle(env, [&] {
		std::string name = s::argument(info, 0, "remote", s::string().optional()).value_or("origin");
		FetchOptions options = s::argument(info, 1, s::object<FetchOptions>().orEmpty());

		auto callbacks = std::make_unique<RemoteCallbacks>(env, options);
		RemoteCallbacks *bridge = callbacks.get();

		return GitTask::start(
			env,
			[location = location(env), name, options = std::move(options), bridge] {
				handle::Repository repository;
				int result = location.open(repository);

				handle::Remote remote;

				if (result >= 0)
					result = git_remote_lookup(std::out_ptr(remote), repository.get(), name.c_str());

				if (result < 0)
					return result;

				git_fetch_options fetch = GIT_FETCH_OPTIONS_INIT;

				if (options.prune)
					fetch.prune = *options.prune ? GIT_FETCH_PRUNE : GIT_FETCH_NO_PRUNE;

				if (options.tags)
					fetch.download_tags = *options.tags;

				if (options.depth)
					fetch.depth = static_cast<int>(*options.depth);

				bridge->apply(fetch.callbacks);

				StringArray refspecs(options.refspecs);

				return git_remote_fetch(remote.get(), refspecs.empty() ? nullptr : refspecs.get(), &fetch, nullptr);
			},
			[](const Napi::Env &env) -> Napi::Value { return env.Undefined(); },
			std::move(callbacks)
		);
	});
}

Value Repository::push(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	return settle(env, [&] {
		std::string name = s::argument(info, 0, "remote", s::string());
		std::vector<std::string> refspecs = s::argument(info, 1, "refspecs", s::array(s::string()));
		PushOptions options = s::argument(info, 2, s::object<PushOptions>().orEmpty());

		auto callbacks = std::make_unique<RemoteCallbacks>(env, options);
		RemoteCallbacks *bridge = callbacks.get();

		if (options.expect) {
			for (const auto &[reference, expected] : *options.expect) {
				if (!reference.starts_with("refs/"))
					throw TypeError::New(
						env, "PushOptions.expect keys must be full reference names, got '" + reference + "'"
					);
			}

			bridge->expect(std::move(*options.expect));
		}

		return GitTask::start(
			env,
			[location = location(env), name, refspecs = std::move(refspecs), bridge] {
				handle::Repository repository;
				int result = location.open(repository);

				handle::Remote remote;

				if (result >= 0)
					result = git_remote_lookup(std::out_ptr(remote), repository.get(), name.c_str());

				if (result < 0)
					return result;

				git_push_options push = GIT_PUSH_OPTIONS_INIT;
				bridge->apply(push.callbacks);

				StringArray array(refspecs);
				return git_remote_push(remote.get(), array.get(), &push);
			},
			[](const Napi::Env &env) -> Napi::Value { return env.Undefined(); },
			std::move(callbacks)
		);
	});
}
