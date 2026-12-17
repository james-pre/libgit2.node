#include "common.hxx"

std::vector<std::string> OwnedStrarray::strings() const {
	std::vector<std::string> result;
	result.reserve(value.count);

	for (std::size_t i = 0; i < value.count; i++)
		result.emplace_back(value.strings[i]);

	return result;
}

StringArray::StringArray(std::vector<std::string> strings) : strings(std::move(strings)) {
	pointers.reserve(this->strings.size());

	for (std::string &string : this->strings)
		pointers.push_back(string.data());

	array.strings = pointers.data();
	array.count = pointers.size();
}

static std::string_view errorCode(int result) {
	switch (result) {
		case GIT_ENOTFOUND: return "ENOTFOUND";
		case GIT_EEXISTS: return "EEXISTS";
		case GIT_EAMBIGUOUS: return "EAMBIGUOUS";
		case GIT_EBUFS: return "EBUFS";
		case GIT_EUSER: return "EUSER";
		case GIT_EBAREREPO: return "EBAREREPO";
		case GIT_EUNBORNBRANCH: return "EUNBORNBRANCH";
		case GIT_EUNMERGED: return "EUNMERGED";
		case GIT_ENONFASTFORWARD: return "ENONFASTFORWARD";
		case GIT_EINVALIDSPEC: return "EINVALIDSPEC";
		case GIT_ECONFLICT: return "ECONFLICT";
		case GIT_ELOCKED: return "ELOCKED";
		case GIT_EMODIFIED: return "EMODIFIED";
		case GIT_EAUTH: return "EAUTH";
		case GIT_ECERTIFICATE: return "ECERTIFICATE";
		case GIT_EAPPLIED: return "EAPPLIED";
		case GIT_EPEEL: return "EPEEL";
		case GIT_EEOF: return "EEOF";
		case GIT_EINVALID: return "EINVALID";
		case GIT_EUNCOMMITTED: return "EUNCOMMITTED";
		case GIT_EDIRECTORY: return "EDIRECTORY";
		case GIT_EMERGECONFLICT: return "EMERGECONFLICT";
		case GIT_PASSTHROUGH: return "PASSTHROUGH";
		case GIT_EMISMATCH: return "EMISMATCH";
		case GIT_EINDEXDIRTY: return "EINDEXDIRTY";
		case GIT_EAPPLYFAIL: return "EAPPLYFAIL";
		case GIT_EOWNER: return "EOWNER";
		case GIT_EUNCHANGED: return "EUNCHANGED";
		case GIT_ENOTSUPPORTED: return "ENOTSUPPORTED";
		case GIT_EREADONLY: return "EREADONLY";
		default: return "ERROR";
	}
}

static std::string_view errorClass(int klass) {
	switch (klass) {
		case GIT_ERROR_NOMEMORY: return "nomemory";
		case GIT_ERROR_OS: return "os";
		case GIT_ERROR_INVALID: return "invalid";
		case GIT_ERROR_REFERENCE: return "reference";
		case GIT_ERROR_ZLIB: return "zlib";
		case GIT_ERROR_REPOSITORY: return "repository";
		case GIT_ERROR_CONFIG: return "config";
		case GIT_ERROR_REGEX: return "regex";
		case GIT_ERROR_ODB: return "odb";
		case GIT_ERROR_INDEX: return "index";
		case GIT_ERROR_OBJECT: return "object";
		case GIT_ERROR_NET: return "net";
		case GIT_ERROR_TAG: return "tag";
		case GIT_ERROR_TREE: return "tree";
		case GIT_ERROR_INDEXER: return "indexer";
		case GIT_ERROR_SSL: return "ssl";
		case GIT_ERROR_SUBMODULE: return "submodule";
		case GIT_ERROR_THREAD: return "thread";
		case GIT_ERROR_STASH: return "stash";
		case GIT_ERROR_CHECKOUT: return "checkout";
		case GIT_ERROR_FETCHHEAD: return "fetchhead";
		case GIT_ERROR_MERGE: return "merge";
		case GIT_ERROR_SSH: return "ssh";
		case GIT_ERROR_FILTER: return "filter";
		case GIT_ERROR_REVERT: return "revert";
		case GIT_ERROR_CALLBACK: return "callback";
		case GIT_ERROR_CHERRYPICK: return "cherrypick";
		case GIT_ERROR_DESCRIBE: return "describe";
		case GIT_ERROR_REBASE: return "rebase";
		case GIT_ERROR_FILESYSTEM: return "filesystem";
		case GIT_ERROR_PATCH: return "patch";
		case GIT_ERROR_WORKTREE: return "worktree";
		case GIT_ERROR_SHA: return "sha";
		case GIT_ERROR_HTTP: return "http";
		case GIT_ERROR_INTERNAL: return "internal";
		case GIT_ERROR_GRAFTS: return "grafts";
		default: return "none";
	}
}

GitFailure captureFailure(int code) {
	const git_error *last = git_error_last();
	bool hasMessage = last && last->message && *last->message;

	return {
		code,
		hasMessage ? last->message : "libgit2 failed with " + std::to_string(code),
		last ? last->klass : GIT_ERROR_NONE,
	};
}

Error createError(const Env &env, const GitFailure &failure) {
	Error error = Error::New(env, failure.message);
	error.Set("code", String::New(env, std::string(errorCode(failure.code))));
	error.Set("errorClass", String::New(env, std::string(errorClass(failure.errorClass))));
	return error;
}

void check(const Env &env, int result) {
	if (result >= 0)
		return;

	throw createError(env, captureFailure(result));
}

handle::Index repositoryIndex(const Env &env, git_repository *repository) {
	handle::Index index;
	check(env, git_repository_index(std::out_ptr(index), repository));
	check(env, git_index_read(index.get(), 0));
	return index;
}

std::vector<std::string> conflictPaths(const Env &env, git_index *index) {
	std::vector<std::string> paths;

	if (!git_index_has_conflicts(index))
		return paths;

	handle::IndexConflictIterator iterator;
	check(env, git_index_conflict_iterator_new(std::out_ptr(iterator), index));

	const git_index_entry *ancestor, *ours, *theirs;

	while (true) {
		int status = git_index_conflict_next(&ancestor, &ours, &theirs, iterator.get());

		if (status == GIT_ITEROVER)
			break;

		check(env, status);

		const git_index_entry *entry = ours ? ours : theirs ? theirs : ancestor;
		paths.emplace_back(entry->path);
	}

	return paths;
}

std::string oidString(const git_oid *oid) {
	char hex[GIT_OID_MAX_HEXSIZE + 1];
	git_oid_tostr(hex, sizeof(hex), oid);
	return hex;
}

handle::Object resolveObject(const Env &env, git_repository *repository, const std::string &spec, git_object_t type) {
	handle::Object object;
	check(env, git_revparse_single(std::out_ptr(object), repository, spec.c_str()));

	if (type == GIT_OBJECT_ANY)
		return object;

	handle::Object peeled;
	check(env, git_object_peel(std::out_ptr(peeled), object.get(), type));
	return peeled;
}

std::string prettifyMessage(const Env &env, const std::string &message) {
	Buf prettified;
	check(env, git_message_prettify(&prettified.value, message.c_str(), 0, '#'));

	std::string result = prettified.string();

	if (result.empty())
		throw Error::New(env, "Message is empty");

	return result;
}

git_oid ExpectedIdSchema::parseValue(const Value &value, const s::ParseContext &context) const {
	git_oid id{};

	if (value.IsNull())
		return id;

	if (!value.IsString())
		s::failExpected(value, context, "an object id or null");

	std::string text = value.As<String>().Utf8Value();

	if (text.size() != GIT_OID_SHA1_HEXSIZE || git_oid_fromstr(&id, text.c_str()) < 0)
		s::fail(value.Env(), context, "must be a full object id, got '" + text + "'");

	return id;
}
