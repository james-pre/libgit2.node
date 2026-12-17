#include "repository.hxx"

#include "js-data.hxx"

struct DiffOptions {
	[[= s::string().optional()]] std::optional<std::string> from;
	[[= s::string().optional()]] std::optional<std::string> to;
	[[= s::boolean().defaultTo(false)]] bool cached;
	[[= s::array(s::string())]] std::vector<std::string> paths = {};
	[[= CountSchema.defaultTo(3)]] unsigned int contextLines;
	[[= s::boolean().defaultTo(false)]] bool untracked;
	[[= s::boolean().defaultTo(false)]] bool renames;
	[[= s::boolean().defaultTo(true)]] bool patch;
};

static handle::Object headTree(const Env &env, git_repository *repository) {
	int unborn = git_repository_head_unborn(repository);
	check(env, unborn);

	if (unborn)
		return nullptr;

	return resolveObject(env, repository, "HEAD", GIT_OBJECT_TREE);
}

Value Repository::diff(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	DiffOptions options = s::argument(info, 0, s::object<DiffOptions>().orEmpty());

	if (options.to && !options.from)
		throw TypeError::New(env, "DiffOptions.to requires DiffOptions.from");

	if (options.to && options.cached)
		throw TypeError::New(env, "DiffOptions.cached cannot be used with DiffOptions.to");

	StringArray paths(options.paths);

	git_diff_options diffOptions = GIT_DIFF_OPTIONS_INIT;
	diffOptions.context_lines = options.contextLines;
	diffOptions.pathspec = *paths.get();

	if (options.untracked)
		diffOptions.flags |=
			GIT_DIFF_INCLUDE_UNTRACKED | GIT_DIFF_RECURSE_UNTRACKED_DIRS | GIT_DIFF_SHOW_UNTRACKED_CONTENT;

	handle::Object from = options.from ? resolveObject(env, repository, *options.from, GIT_OBJECT_TREE)
									   : (options.cached ? headTree(env, repository) : nullptr);
	git_tree *fromTree = reinterpret_cast<git_tree *>(from.get());

	handle::Diff diff;

	if (options.to) {
		handle::Object to = resolveObject(env, repository, *options.to, GIT_OBJECT_TREE);
		check(
			env,
			git_diff_tree_to_tree(
				std::out_ptr(diff), repository, fromTree, reinterpret_cast<git_tree *>(to.get()), &diffOptions
			)
		);
	} else if (options.cached) {
		check(env, git_diff_tree_to_index(std::out_ptr(diff), repository, fromTree, nullptr, &diffOptions));
	} else if (options.from) {
		check(env, git_diff_tree_to_workdir_with_index(std::out_ptr(diff), repository, fromTree, &diffOptions));
	} else {
		check(env, git_diff_index_to_workdir(std::out_ptr(diff), repository, nullptr, &diffOptions));
	}

	if (options.renames) {
		git_diff_find_options find = GIT_DIFF_FIND_OPTIONS_INIT;
		find.flags = GIT_DIFF_FIND_RENAMES;
		check(env, git_diff_find_similar(diff.get(), &find));
	}

	return fromDiff(env, diff.get(), options.patch);
}
