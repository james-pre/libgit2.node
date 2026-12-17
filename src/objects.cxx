#include "repository.hxx"

#include "js-data.hxx"

struct LogOptions {
	[[= s::array(s::string())]] std::vector<std::string> from = {};
	[[= s::array(s::string())]] std::vector<std::string> hide = {};
	[[= s::enumeration<unsigned int>(
		s::choice("none", GIT_SORT_NONE),
		s::choice("time", GIT_SORT_TIME),
		s::choice("topological", GIT_SORT_TOPOLOGICAL | GIT_SORT_TIME)
	)]] unsigned int order = GIT_SORT_TIME;
	[[= s::boolean().defaultTo(false)]] bool reverse;
	[[= s::boolean().defaultTo(false)]] bool firstParent;
	[[= CountSchema.optional()]] std::optional<unsigned int> limit;
};

Value Repository::revparse(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string spec = s::argument(info, 0, "spec", s::string());
	handle::Object object = resolveObject(env, get(env), spec, GIT_OBJECT_ANY);

	return fromOid(env, git_object_id(object.get()));
}

Value Repository::getCommit(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string spec = s::argument(info, 0, "spec", s::string());
	handle::Object commit = resolveObject(env, get(env), spec, GIT_OBJECT_COMMIT);

	return fromCommit(env, reinterpret_cast<git_commit *>(commit.get()));
}

Value Repository::isAncestor(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string ancestor = s::argument(info, 0, "ancestor", s::string());
	std::string descendant = s::argument(info, 1, "descendant", s::string());

	handle::Object ancestorCommit = resolveObject(env, repository, ancestor, GIT_OBJECT_COMMIT);
	handle::Object descendantCommit = resolveObject(env, repository, descendant, GIT_OBJECT_COMMIT);

	const git_oid *ancestorId = git_object_id(ancestorCommit.get());
	const git_oid *descendantId = git_object_id(descendantCommit.get());

	if (git_oid_equal(ancestorId, descendantId))
		return Boolean::New(env, true);

	int result = git_graph_descendant_of(repository, descendantId, ancestorId);
	check(env, result);

	return Boolean::New(env, result == 1);
}

Value Repository::log(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	LogOptions options = s::argument(info, 0, s::object<LogOptions>().orEmpty());

	unsigned int sort = options.order;

	if (options.reverse)
		sort |= GIT_SORT_REVERSE;

	Array result = Array::New(env);

	if (options.from.empty()) {
		int unborn = git_repository_head_unborn(repository);
		check(env, unborn);

		if (unborn)
			return result;
	}

	handle::Revwalk walk;
	check(env, git_revwalk_new(std::out_ptr(walk), repository));
	check(env, git_revwalk_sorting(walk.get(), sort));

	if (options.firstParent)
		check(env, git_revwalk_simplify_first_parent(walk.get()));

	if (options.from.empty())
		check(env, git_revwalk_push_head(walk.get()));

	for (const std::string &spec : options.from) {
		handle::Object commit = resolveObject(env, repository, spec, GIT_OBJECT_COMMIT);
		check(env, git_revwalk_push(walk.get(), git_object_id(commit.get())));
	}

	for (const std::string &spec : options.hide) {
		handle::Object commit = resolveObject(env, repository, spec, GIT_OBJECT_COMMIT);
		check(env, git_revwalk_hide(walk.get(), git_object_id(commit.get())));
	}

	git_oid id;

	while (!options.limit || result.Length() < *options.limit) {
		int status = git_revwalk_next(&id, walk.get());

		if (status == GIT_ITEROVER)
			break;

		check(env, status);

		handle::Object commit;
		check(env, git_object_lookup(std::out_ptr(commit), repository, &id, GIT_OBJECT_COMMIT));
		result.Set(result.Length(), fromCommit(env, reinterpret_cast<git_commit *>(commit.get())));
	}

	return result;
}

Value Repository::getTree(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string spec = s::argument(info, 0, "spec", s::string());
	handle::Object object = resolveObject(env, get(env), spec, GIT_OBJECT_TREE);

	git_tree *tree = reinterpret_cast<git_tree *>(object.get());
	std::size_t count = git_tree_entrycount(tree);

	Array result = Array::New(env, count);

	for (std::size_t i = 0; i < count; i++)
		result.Set(i, fromTreeEntry(env, git_tree_entry_byindex(tree, i)));

	return result;
}

Value Repository::readBlob(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string spec = s::argument(info, 0, "spec", s::string());
	handle::Object object = resolveObject(env, get(env), spec, GIT_OBJECT_BLOB);

	git_blob *blob = reinterpret_cast<git_blob *>(object.get());

	return Buffer<uint8_t>::Copy(
		env, static_cast<const uint8_t *>(git_blob_rawcontent(blob)), static_cast<std::size_t>(git_blob_rawsize(blob))
	);
}
