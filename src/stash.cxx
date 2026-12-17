#include "repository.hxx"

#include "js-data.hxx"

struct StashOptions {
	[[= s::string().optional()]] std::optional<std::string> message;
	[[= s::object<SignatureInit>().optional()]] std::optional<SignatureInit> stasher;
	[[= s::boolean().defaultTo(false)]] bool keepIndex;
	[[= s::boolean().defaultTo(false)]] bool includeUntracked;
	[[= s::boolean().defaultTo(false)]] bool includeIgnored;
};

struct ApplyStashOptions {
	[[= s::boolean().defaultTo(false)]] bool reinstateIndex;
};

constexpr auto StashIndexSchema = CountSchema.defaultTo(0);

Value Repository::stash(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	StashOptions options = s::argument(info, 0, s::object<StashOptions>().orEmpty());

	handle::Signature stasher = createSignature(env, repository, options.stasher);

	git_stash_save_options save = GIT_STASH_SAVE_OPTIONS_INIT;
	save.stasher = stasher.get();

	if (options.message)
		save.message = options.message->c_str();

	if (options.keepIndex)
		save.flags |= GIT_STASH_KEEP_INDEX;

	if (options.includeUntracked)
		save.flags |= GIT_STASH_INCLUDE_UNTRACKED;

	if (options.includeIgnored)
		save.flags |= GIT_STASH_INCLUDE_IGNORED;

	git_oid id;
	int result = git_stash_save_with_opts(&id, repository, &save);

	if (result == GIT_ENOTFOUND)
		return env.Null();

	check(env, result);
	return fromOid(env, &id);
}

struct StashEntry {
	std::size_t index;
	std::string message;
	git_oid id;
};

static int collectStash(std::size_t index, const char *message, const git_oid *id, void *payload) {
	static_cast<std::vector<StashEntry> *>(payload)->push_back({index, message ? message : "", *id});
	return 0;
}

Value Repository::stashes(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::vector<StashEntry> entries;
	check(env, git_stash_foreach(get(env), collectStash, &entries));

	Array result = Array::New(env, entries.size());

	for (std::size_t i = 0; i < entries.size(); i++) {
		Object entry = Object::New(env);
		entry.Set("index", static_cast<double>(entries[i].index));
		entry.Set("message", entries[i].message);
		entry.Set("id", fromOid(env, &entries[i].id));
		result.Set(i, entry);
	}

	return result;
}

static git_stash_apply_options applyOptions(const ApplyStashOptions &options) {
	git_stash_apply_options apply = GIT_STASH_APPLY_OPTIONS_INIT;

	if (options.reinstateIndex)
		apply.flags |= GIT_STASH_APPLY_REINSTATE_INDEX;

	return apply;
}

Value Repository::applyStash(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	unsigned int index = s::argument(info, 0, "index", StashIndexSchema);
	git_stash_apply_options apply = applyOptions(s::argument(info, 1, s::object<ApplyStashOptions>().orEmpty()));

	check(env, git_stash_apply(get(env), index, &apply));
	return env.Undefined();
}

Value Repository::popStash(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	unsigned int index = s::argument(info, 0, "index", StashIndexSchema);
	git_stash_apply_options apply = applyOptions(s::argument(info, 1, s::object<ApplyStashOptions>().orEmpty()));

	check(env, git_stash_pop(get(env), index, &apply));
	return env.Undefined();
}

Value Repository::dropStash(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	unsigned int index = s::argument(info, 0, "index", StashIndexSchema);

	check(env, git_stash_drop(get(env), index));
	return env.Undefined();
}
