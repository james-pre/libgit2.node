#include "repository.hxx"

#include "js-data.hxx"

struct RebaseOptions {
	[[= s::string().optional()]] std::optional<std::string> onto;
	[[= s::string().optional()]] std::optional<std::string> branch;
	[[= s::object<SignatureInit>().optional()]] std::optional<SignatureInit> committer;
};

struct ContinueRebaseOptions {
	[[= s::object<SignatureInit>().optional()]] std::optional<SignatureInit> committer;
};

struct CherryPickOptions {
	[[= CountSchema.min(1).optional()]] std::optional<unsigned int> mainline;
	[[= s::boolean().defaultTo(true)]] bool commit;
	[[= s::object<SignatureInit>().optional()]] std::optional<SignatureInit> committer;
};

static handle::AnnotatedCommit annotatedCommit(const Env &env, git_repository *repository, const std::string &spec) {
	handle::AnnotatedCommit commit;
	check(env, git_annotated_commit_from_revspec(std::out_ptr(commit), repository, spec.c_str()));
	return commit;
}

static Object rebaseResult(
	const Env &env,
	std::string_view status,
	const std::vector<std::string> &commits,
	const std::vector<std::string> &conflicts
) {
	Object result = Object::New(env);
	result.Set("status", std::string(status));
	result.Set("commits", fromStrings(env, commits));
	result.Set("conflicts", fromStrings(env, conflicts));
	return result;
}

/** Commits the current operation unless it has conflicts, returning the conflicting paths. */
static std::vector<std::string> commitOperation(
	const Env &env,
	git_repository *repository,
	git_rebase *rebase,
	const git_signature *committer,
	std::vector<std::string> &commits
) {
	handle::Index index = repositoryIndex(env, repository);
	std::vector<std::string> conflicts = conflictPaths(env, index.get());

	if (!conflicts.empty())
		return conflicts;

	git_oid id;
	int result = git_rebase_commit(&id, rebase, nullptr, committer, nullptr, nullptr);

	if (result == GIT_EAPPLIED)
		return conflicts;

	check(env, result);
	commits.push_back(oidString(&id));

	return conflicts;
}

/** Applies the remaining operations, stopping at the first one with conflicts. */
static Object runRebase(
	const Env &env,
	git_repository *repository,
	git_rebase *rebase,
	const git_signature *committer,
	bool commitCurrent
) {
	std::vector<std::string> commits;

	if (commitCurrent) {
		std::vector<std::string> conflicts = commitOperation(env, repository, rebase, committer, commits);

		if (!conflicts.empty())
			return rebaseResult(env, "conflicted", commits, conflicts);
	}

	while (true) {
		git_rebase_operation *operation;
		int status = git_rebase_next(&operation, rebase);

		if (status == GIT_ITEROVER)
			break;

		check(env, status);

		std::vector<std::string> conflicts = commitOperation(env, repository, rebase, committer, commits);

		if (!conflicts.empty())
			return rebaseResult(env, "conflicted", commits, conflicts);
	}

	check(env, git_rebase_finish(rebase, committer));

	return rebaseResult(env, "completed", commits, {});
}

static handle::Rebase openRebase(const Env &env, git_repository *repository) {
	git_rebase_options options = GIT_REBASE_OPTIONS_INIT;

	handle::Rebase rebase;
	int result = git_rebase_open(std::out_ptr(rebase), repository, &options);

	if (result == GIT_ENOTFOUND)
		throw Error::New(env, "No rebase is in progress");

	check(env, result);
	return rebase;
}

Value Repository::rebase(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string upstreamSpec = s::argument(info, 0, "upstream", s::string());
	RebaseOptions options = s::argument(info, 1, s::object<RebaseOptions>().orEmpty());

	handle::Signature committer = createSignature(env, repository, options.committer);
	handle::AnnotatedCommit upstream = annotatedCommit(env, repository, upstreamSpec);

	handle::AnnotatedCommit onto;

	if (options.onto)
		onto = annotatedCommit(env, repository, *options.onto);

	handle::AnnotatedCommit branch;

	if (options.branch) {
		handle::Reference reference;
		check(env, git_branch_lookup(std::out_ptr(reference), repository, options.branch->c_str(), GIT_BRANCH_LOCAL));
		check(env, git_annotated_commit_from_ref(std::out_ptr(branch), repository, reference.get()));
	}

	git_rebase_options rebaseOptions = GIT_REBASE_OPTIONS_INIT;

	handle::Rebase rebase;
	check(
		env, git_rebase_init(std::out_ptr(rebase), repository, branch.get(), upstream.get(), onto.get(), &rebaseOptions)
	);

	return runRebase(env, repository, rebase.get(), committer.get(), false);
}

Value Repository::continueRebase(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	ContinueRebaseOptions options = s::argument(info, 0, s::object<ContinueRebaseOptions>().orEmpty());

	handle::Signature committer = createSignature(env, repository, options.committer);
	handle::Rebase rebase = openRebase(env, repository);

	bool hasCurrent = git_rebase_operation_current(rebase.get()) != GIT_REBASE_NO_OPERATION;

	return runRebase(env, repository, rebase.get(), committer.get(), hasCurrent);
}

Value Repository::abortRebase(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	handle::Rebase rebase = openRebase(env, get(env));
	check(env, git_rebase_abort(rebase.get()));

	return env.Undefined();
}

Value Repository::cherryPick(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string spec = s::argument(info, 0, "spec", s::string());
	CherryPickOptions options = s::argument(info, 1, s::object<CherryPickOptions>().orEmpty());

	handle::Object picked = resolveObject(env, repository, spec, GIT_OBJECT_COMMIT);
	git_commit *pickedCommit = reinterpret_cast<git_commit *>(picked.get());

	git_cherrypick_options cherryPick = GIT_CHERRYPICK_OPTIONS_INIT;

	if (options.mainline)
		cherryPick.mainline = *options.mainline;

	check(env, git_cherrypick(repository, pickedCommit, &cherryPick));

	handle::Index index = repositoryIndex(env, repository);
	std::vector<std::string> conflicts = conflictPaths(env, index.get());

	Object result = Object::New(env);
	result.Set("conflicts", fromStrings(env, conflicts));

	if (!conflicts.empty() || !options.commit) {
		result.Set("commit", env.Null());
		return result;
	}

	handle::Signature committer = createSignature(env, repository, options.committer);

	git_oid treeId;
	check(env, git_index_write_tree(&treeId, index.get()));

	handle::Object tree;
	check(env, git_object_lookup(std::out_ptr(tree), repository, &treeId, GIT_OBJECT_TREE));

	handle::Object head = resolveObject(env, repository, "HEAD", GIT_OBJECT_COMMIT);
	const git_commit *parents[] = {reinterpret_cast<const git_commit *>(head.get())};

	git_oid id;
	check(
		env,
		git_commit_create(
			&id,
			repository,
			"HEAD",
			git_commit_author(pickedCommit),
			committer.get(),
			git_commit_message_encoding(pickedCommit),
			git_commit_message(pickedCommit),
			reinterpret_cast<const git_tree *>(tree.get()),
			1,
			parents
		)
	);

	check(env, git_repository_state_cleanup(repository));

	handle::Object created;
	check(env, git_object_lookup(std::out_ptr(created), repository, &id, GIT_OBJECT_COMMIT));
	result.Set("commit", fromCommit(env, reinterpret_cast<git_commit *>(created.get())));

	return result;
}
