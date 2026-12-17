#include "repository.hxx"

#include "js-data.hxx"

struct StatusOptions {
	[[= s::boolean().defaultTo(true)]] bool untracked;
	[[= s::boolean().defaultTo(false)]] bool ignored;
	[[= s::boolean().defaultTo(false)]] bool renames;
	[[= s::array(s::string())]] std::vector<std::string> paths = {};
};

struct AddOptions {
	[[= s::boolean().defaultTo(false)]] bool force;
};

struct CommitOptions {
	[[= s::string()]] std::string message;
	[[= s::object<SignatureInit>().optional()]] std::optional<SignatureInit> author;
	[[= s::object<SignatureInit>().optional()]] std::optional<SignatureInit> committer;
	[[= s::string().optional()]] std::optional<std::string> updateRef = "HEAD";
	[[= s::boolean().defaultTo(false)]] bool allowEmpty;
};

struct CheckoutOptions {
	[[= s::boolean().defaultTo(false)]] bool force;
};

struct ResetOptions {
	[[= s::enumeration(
		s::choice("soft", GIT_RESET_SOFT),
		s::choice("mixed", GIT_RESET_MIXED),
		s::choice("hard", GIT_RESET_HARD)
	)]] git_reset_t mode = GIT_RESET_MIXED;
};

enum class FastForward { allow, only, never };

struct MergeOptions {
	[[= s::enumeration(
		s::choice("allow", FastForward::allow),
		s::choice("only", FastForward::only),
		s::choice("never", FastForward::never)
	)]] FastForward fastForward = FastForward::allow;
};

static handle::Index repositoryIndex(const Env &env, git_repository *repository) {
	handle::Index index;
	check(env, git_repository_index(std::out_ptr(index), repository));
	return index;
}

Value Repository::status(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	StatusOptions options = s::argument(info, 0, s::object<StatusOptions>().orEmpty());
	StringArray paths(options.paths);

	git_status_options status = GIT_STATUS_OPTIONS_INIT;
	status.show = GIT_STATUS_SHOW_INDEX_AND_WORKDIR;
	status.flags = 0;
	status.pathspec = *paths.get();

	if (options.untracked)
		status.flags |= GIT_STATUS_OPT_INCLUDE_UNTRACKED | GIT_STATUS_OPT_RECURSE_UNTRACKED_DIRS;

	if (options.ignored)
		status.flags |= GIT_STATUS_OPT_INCLUDE_IGNORED | GIT_STATUS_OPT_RECURSE_IGNORED_DIRS;

	if (options.renames)
		status.flags |= GIT_STATUS_OPT_RENAMES_HEAD_TO_INDEX | GIT_STATUS_OPT_RENAMES_INDEX_TO_WORKDIR;

	handle::StatusList list;
	check(env, git_status_list_new(std::out_ptr(list), get(env), &status));

	std::size_t count = git_status_list_entrycount(list.get());
	Array result = Array::New(env, count);

	for (std::size_t i = 0; i < count; i++)
		result.Set(i, fromStatusEntry(env, git_status_byindex(list.get(), i)));

	return result;
}

Value Repository::add(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	StringArray paths(s::argument(info, 0, "paths", s::array(s::string())));
	AddOptions options = s::argument(info, 1, s::object<AddOptions>().orEmpty());

	handle::Index index = repositoryIndex(env, get(env));

	unsigned int flags = options.force ? GIT_INDEX_ADD_FORCE : GIT_INDEX_ADD_DEFAULT;

	check(env, git_index_add_all(index.get(), paths.get(), flags, nullptr, nullptr));
	check(env, git_index_update_all(index.get(), paths.get(), nullptr, nullptr));
	check(env, git_index_write(index.get()));

	return env.Undefined();
}

Value Repository::unstage(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	StringArray paths(s::argument(info, 0, "paths", s::array(s::string())));

	int unborn = git_repository_head_unborn(repository);
	check(env, unborn);

	handle::Object head;

	if (!unborn)
		head = resolveObject(env, repository, "HEAD", GIT_OBJECT_COMMIT);

	check(env, git_reset_default(repository, head.get(), paths.get()));

	return env.Undefined();
}

static int collectMergeHead(const git_oid *id, void *payload) {
	static_cast<std::vector<git_oid> *>(payload)->push_back(*id);
	return 0;
}

Value Repository::commit(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	CommitOptions options = s::argument(info, 0, s::object<CommitOptions>());

	std::string message = prettifyMessage(env, options.message);
	handle::Signature author = createSignature(env, repository, options.author);
	handle::Signature committer = options.committer || ::defaultSignature(env, repository)
									  ? createSignature(env, repository, options.committer)
									  : createSignature(env, repository, options.author);

	handle::Index index = repositoryIndex(env, repository);

	if (git_index_has_conflicts(index.get()))
		throw Error::New(env, "Cannot commit with unresolved conflicts");

	git_oid treeId;
	check(env, git_index_write_tree(&treeId, index.get()));

	handle::Object tree;
	check(env, git_object_lookup(std::out_ptr(tree), repository, &treeId, GIT_OBJECT_TREE));

	std::string parentReference = options.updateRef.value_or("HEAD");
	std::vector<git_oid> parentIds;

	git_oid parentId;
	int parentStatus = git_reference_name_to_id(&parentId, repository, parentReference.c_str());

	if (parentStatus == 0)
		parentIds.push_back(parentId);
	else if (parentStatus != GIT_ENOTFOUND && parentStatus != GIT_EUNBORNBRANCH)
		check(env, parentStatus);

	bool merging = false;

	if (parentReference == "HEAD" && git_repository_state(repository) == GIT_REPOSITORY_STATE_MERGE) {
		int status = git_repository_mergehead_foreach(repository, collectMergeHead, &parentIds);

		if (status != GIT_ENOTFOUND)
			check(env, status);

		merging = parentIds.size() > 1;
	}

	std::vector<handle::Object> parents;
	std::vector<const git_commit *> parentPointers;

	for (const git_oid &id : parentIds) {
		handle::Object parent;
		check(env, git_object_lookup(std::out_ptr(parent), repository, &id, GIT_OBJECT_COMMIT));
		parentPointers.push_back(reinterpret_cast<const git_commit *>(parent.get()));
		parents.push_back(std::move(parent));
	}

	if (!options.allowEmpty && !merging) {
		bool empty = parentPointers.empty() ? git_index_entrycount(index.get()) == 0
											: git_oid_equal(&treeId, git_commit_tree_id(parentPointers.front()));

		if (empty)
			throw Error::New(env, "Nothing to commit");
	}

	git_oid id;
	check(
		env,
		git_commit_create(
			&id,
			repository,
			options.updateRef ? options.updateRef->c_str() : nullptr,
			author.get(),
			committer.get(),
			nullptr,
			message.c_str(),
			reinterpret_cast<const git_tree *>(tree.get()),
			parentPointers.size(),
			parentPointers.data()
		)
	);

	if (merging)
		check(env, git_repository_state_cleanup(repository));

	handle::Object created;
	check(env, git_object_lookup(std::out_ptr(created), repository, &id, GIT_OBJECT_COMMIT));

	return fromCommit(env, reinterpret_cast<git_commit *>(created.get()));
}

Value Repository::checkout(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string spec = s::argument(info, 0, "spec", s::string());
	CheckoutOptions options = s::argument(info, 1, s::object<CheckoutOptions>().orEmpty());

	git_checkout_options checkout = GIT_CHECKOUT_OPTIONS_INIT;
	checkout.checkout_strategy = options.force ? GIT_CHECKOUT_FORCE : GIT_CHECKOUT_SAFE;

	std::string branchName = spec.starts_with("refs/heads/") ? spec.substr(11) : spec;

	handle::Reference branch;
	int status = git_branch_lookup(std::out_ptr(branch), repository, branchName.c_str(), GIT_BRANCH_LOCAL);

	if (status == 0) {
		handle::Object commit;
		check(env, git_reference_peel(std::out_ptr(commit), branch.get(), GIT_OBJECT_COMMIT));
		check(env, git_checkout_tree(repository, commit.get(), &checkout));
		check(env, git_repository_set_head(repository, git_reference_name(branch.get())));
		return env.Undefined();
	}

	if (status != GIT_ENOTFOUND && status != GIT_EINVALIDSPEC)
		check(env, status);

	handle::Object commit = resolveObject(env, repository, spec, GIT_OBJECT_COMMIT);
	check(env, git_checkout_tree(repository, commit.get(), &checkout));
	check(env, git_repository_set_head_detached(repository, git_object_id(commit.get())));

	return env.Undefined();
}

Value Repository::reset(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string spec = s::argument(info, 0, "spec", s::string());
	ResetOptions options = s::argument(info, 1, s::object<ResetOptions>().orEmpty());

	handle::Object commit = resolveObject(env, repository, spec, GIT_OBJECT_COMMIT);

	check(env, git_reset(repository, commit.get(), options.mode, nullptr));

	return env.Undefined();
}

static Object mergeResult(const Env &env, std::string_view type, const std::vector<std::string> &conflicts) {
	Object result = Object::New(env);
	result.Set("type", std::string(type));
	result.Set("conflicts", fromStrings(env, conflicts));
	return result;
}

static void fastForward(const Env &env, git_repository *repository, const git_oid *target, bool unborn) {
	handle::Object commit;
	check(env, git_object_lookup(std::out_ptr(commit), repository, target, GIT_OBJECT_COMMIT));

	git_checkout_options checkout = GIT_CHECKOUT_OPTIONS_INIT;
	checkout.checkout_strategy = GIT_CHECKOUT_SAFE;
	check(env, git_checkout_tree(repository, commit.get(), &checkout));

	if (unborn) {
		handle::Reference head;
		check(env, git_reference_lookup(std::out_ptr(head), repository, "HEAD"));

		handle::Reference created;
		check(
			env,
			git_reference_create(
				std::out_ptr(created),
				repository,
				git_reference_symbolic_target(head.get()),
				target,
				0,
				"merge: Fast-forward"
			)
		);

		return;
	}

	handle::Reference head;
	check(env, git_repository_head(std::out_ptr(head), repository));

	handle::Reference updated;
	check(env, git_reference_set_target(std::out_ptr(updated), head.get(), target, "merge: Fast-forward"));
}

Value Repository::merge(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string spec = s::argument(info, 0, "spec", s::string());
	MergeOptions options = s::argument(info, 1, s::object<MergeOptions>().orEmpty());

	FastForward mode = options.fastForward;

	handle::AnnotatedCommit theirs;
	check(env, git_annotated_commit_from_revspec(std::out_ptr(theirs), repository, spec.c_str()));

	const git_annotated_commit *heads[] = {theirs.get()};

	git_merge_analysis_t analysis;
	git_merge_preference_t preference;
	check(env, git_merge_analysis(&analysis, &preference, repository, heads, 1));

	if (analysis & GIT_MERGE_ANALYSIS_UP_TO_DATE)
		return mergeResult(env, "up-to-date", {});

	bool canFastForward = analysis & (GIT_MERGE_ANALYSIS_FASTFORWARD | GIT_MERGE_ANALYSIS_UNBORN);

	if (canFastForward && (mode != FastForward::never || (analysis & GIT_MERGE_ANALYSIS_UNBORN))) {
		fastForward(env, repository, git_annotated_commit_id(theirs.get()), analysis & GIT_MERGE_ANALYSIS_UNBORN);
		return mergeResult(env, "fast-forward", {});
	}

	if (mode == FastForward::only)
		throw Error::New(env, "Cannot fast-forward to " + spec);

	git_merge_options merge = GIT_MERGE_OPTIONS_INIT;
	git_checkout_options checkout = GIT_CHECKOUT_OPTIONS_INIT;
	checkout.checkout_strategy = GIT_CHECKOUT_SAFE | GIT_CHECKOUT_ALLOW_CONFLICTS;

	check(env, git_merge(repository, heads, 1, &merge, &checkout));

	handle::Index index = repositoryIndex(env, repository);
	std::vector<std::string> conflicts;

	if (git_index_has_conflicts(index.get())) {
		handle::IndexConflictIterator iterator;
		check(env, git_index_conflict_iterator_new(std::out_ptr(iterator), index.get()));

		const git_index_entry *ancestor, *ours, *theirsEntry;

		while (true) {
			int status = git_index_conflict_next(&ancestor, &ours, &theirsEntry, iterator.get());

			if (status == GIT_ITEROVER)
				break;

			check(env, status);

			const git_index_entry *entry = ours ? ours : theirsEntry ? theirsEntry : ancestor;
			conflicts.emplace_back(entry->path);
		}
	}

	return mergeResult(env, "merge", conflicts);
}
