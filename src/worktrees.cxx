#include "repository.hxx"

#include "js-data.hxx"

struct AddWorktreeOptions {
	[[= s::string().optional()]] std::optional<std::string> branch;
	[[= s::boolean().defaultTo(false)]] bool lock;
};

struct PruneWorktreeOptions {
	[[= s::boolean().defaultTo(false)]] bool valid;
	[[= s::boolean().defaultTo(false)]] bool locked;
	[[= s::boolean().defaultTo(false)]] bool workingTree;
};

static handle::Worktree lookupWorktree(const Env &env, git_repository *repository, const std::string &name) {
	handle::Worktree worktree;
	check(env, git_worktree_lookup(std::out_ptr(worktree), repository, name.c_str()));
	return worktree;
}

static Object fromWorktree(const Env &env, git_worktree *worktree) {
	Object result = Object::New(env);

	result.Set("name", git_worktree_name(worktree));
	result.Set("path", git_worktree_path(worktree));

	Buf reason;
	int locked = git_worktree_is_locked(&reason.value, worktree);
	check(env, locked);

	result.Set("locked", locked > 0);
	result.Set("lockReason", locked > 0 && reason.value.size ? Value(String::New(env, reason.string())) : env.Null());
	result.Set("valid", git_worktree_validate(worktree) == 0);

	return result;
}

Value Repository::worktrees(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	OwnedStrarray names;
	check(env, git_worktree_list(&names.value, repository));

	Array result = Array::New(env, names.value.count);

	for (std::size_t i = 0; i < names.value.count; i++)
		result.Set(i, fromWorktree(env, lookupWorktree(env, repository, names.value.strings[i]).get()));

	return result;
}

Value Repository::getWorktree(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());

	handle::Worktree worktree;
	int result = git_worktree_lookup(std::out_ptr(worktree), get(env), name.c_str());

	if (result == GIT_ENOTFOUND)
		return env.Null();

	check(env, result);
	return fromWorktree(env, worktree.get());
}

Value Repository::addWorktree(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string name = s::argument(info, 0, "name", s::string());
	std::string path = s::argument(info, 1, "path", s::string());
	AddWorktreeOptions options = s::argument(info, 2, s::object<AddWorktreeOptions>().orEmpty());

	git_worktree_add_options add = GIT_WORKTREE_ADD_OPTIONS_INIT;
	add.lock = options.lock;

	handle::Reference branch;

	if (options.branch) {
		check(env, git_branch_lookup(std::out_ptr(branch), repository, options.branch->c_str(), GIT_BRANCH_LOCAL));
		add.ref = branch.get();
	}

	handle::Worktree worktree;
	check(env, git_worktree_add(std::out_ptr(worktree), repository, name.c_str(), path.c_str(), &add));

	return fromWorktree(env, worktree.get());
}

Value Repository::lockWorktree(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());
	std::optional<std::string> reason = s::argument(info, 1, "reason", s::string().optional());

	handle::Worktree worktree = lookupWorktree(env, get(env), name);
	check(env, git_worktree_lock(worktree.get(), reason ? reason->c_str() : nullptr));

	return env.Undefined();
}

Value Repository::unlockWorktree(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());

	handle::Worktree worktree = lookupWorktree(env, get(env), name);

	int result = git_worktree_unlock(worktree.get());
	check(env, result);

	return Boolean::New(env, result == 0);
}

Value Repository::pruneWorktree(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());
	PruneWorktreeOptions options = s::argument(info, 1, s::object<PruneWorktreeOptions>().orEmpty());

	git_worktree_prune_options prune = GIT_WORKTREE_PRUNE_OPTIONS_INIT;

	if (options.valid)
		prune.flags |= GIT_WORKTREE_PRUNE_VALID;

	if (options.locked)
		prune.flags |= GIT_WORKTREE_PRUNE_LOCKED;

	if (options.workingTree)
		prune.flags |= GIT_WORKTREE_PRUNE_WORKING_TREE;

	handle::Worktree worktree = lookupWorktree(env, get(env), name);
	check(env, git_worktree_prune(worktree.get(), &prune));

	return env.Undefined();
}

Value Repository::openWorktree(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());

	handle::Worktree worktree = lookupWorktree(env, get(env), name);

	handle::Repository opened;
	check(env, git_repository_open_from_worktree(std::out_ptr(opened), worktree.get()));

	return wrap(env, std::move(opened));
}
