#include "js-data.hxx"

handle::Signature defaultSignature(const Env &env, git_repository *repository) {
	handle::Signature signature;
	int result = git_signature_default(std::out_ptr(signature), repository);

	if (result == GIT_ENOTFOUND)
		return nullptr;

	check(env, result);
	return signature;
}

handle::Signature createSignature(
	const Env &env,
	git_repository *repository,
	const std::optional<SignatureInit> &init
) {
	if (!init) {
		handle::Signature signature = defaultSignature(env, repository);

		if (!signature)
			throw Error::New(env, "No signature given and user.name or user.email is not configured");

		return signature;
	}

	handle::Signature signature;

	if (!init->time && !init->offset) {
		check(env, git_signature_now(std::out_ptr(signature), init->name.c_str(), init->email.c_str()));
		return signature;
	}

	auto time = init->time.value_or(std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now()));

	check(
		env,
		git_signature_new(
			std::out_ptr(signature),
			init->name.c_str(),
			init->email.c_str(),
			std::chrono::floor<std::chrono::seconds>(time).time_since_epoch().count(),
			init->offset.value_or(0)
		)
	);

	return signature;
}

Value fromNullableString(const Env &env, const char *value) {
	if (!value)
		return env.Null();

	return String::New(env, value);
}

Array fromStrings(const Env &env, const std::vector<std::string> &strings) {
	Array result = Array::New(env, strings.size());

	for (std::size_t i = 0; i < strings.size(); i++)
		result.Set(i, String::New(env, strings[i]));

	return result;
}

Value fromOid(const Env &env, const git_oid *oid) {
	return String::New(env, oidString(oid));
}

std::string_view objectTypeName(git_object_t type) {
	switch (type) {
		case GIT_OBJECT_COMMIT: return "commit";
		case GIT_OBJECT_TREE: return "tree";
		case GIT_OBJECT_BLOB: return "blob";
		case GIT_OBJECT_TAG: return "tag";
		default: return "unknown";
	}
}

std::string_view repositoryStateName(int state) {
	switch (state) {
		case GIT_REPOSITORY_STATE_MERGE: return "merge";
		case GIT_REPOSITORY_STATE_REVERT: return "revert";
		case GIT_REPOSITORY_STATE_REVERT_SEQUENCE: return "revert-sequence";
		case GIT_REPOSITORY_STATE_CHERRYPICK: return "cherry-pick";
		case GIT_REPOSITORY_STATE_CHERRYPICK_SEQUENCE: return "cherry-pick-sequence";
		case GIT_REPOSITORY_STATE_BISECT: return "bisect";
		case GIT_REPOSITORY_STATE_REBASE: return "rebase";
		case GIT_REPOSITORY_STATE_REBASE_INTERACTIVE: return "rebase-interactive";
		case GIT_REPOSITORY_STATE_REBASE_MERGE: return "rebase-merge";
		case GIT_REPOSITORY_STATE_APPLY_MAILBOX: return "apply-mailbox";
		case GIT_REPOSITORY_STATE_APPLY_MAILBOX_OR_REBASE: return "apply-mailbox-or-rebase";
		default: return "none";
	}
}

Object fromSignature(const Env &env, const git_signature *signature) {
	Object result = Object::New(env);

	result.Set("name", signature->name);
	result.Set("email", signature->email);
	result.Set("time", Date::New(env, static_cast<double>(signature->when.time) * 1000));
	result.Set("offset", signature->when.offset);

	return result;
}

std::optional<SignatureData> copySignature(const git_signature *signature) {
	if (!signature)
		return std::nullopt;

	return SignatureData{signature->name, signature->email, signature->when.time, signature->when.offset};
}

Value fromSignatureData(const Env &env, const std::optional<SignatureData> &signature) {
	if (!signature)
		return env.Null();

	Object result = Object::New(env);
	result.Set("name", signature->name);
	result.Set("email", signature->email);
	result.Set("time", Date::New(env, static_cast<double>(signature->time) * 1000));
	result.Set("offset", signature->offset);
	return result;
}

Object fromCommit(const Env &env, git_commit *commit) {
	Object result = Object::New(env);

	result.Set("id", fromOid(env, git_commit_id(commit)));
	result.Set("tree", fromOid(env, git_commit_tree_id(commit)));

	unsigned int parentCount = git_commit_parentcount(commit);
	Array parents = Array::New(env, parentCount);

	for (unsigned int i = 0; i < parentCount; i++)
		parents.Set(i, fromOid(env, git_commit_parent_id(commit, i)));

	result.Set("parents", parents);
	result.Set("author", fromSignature(env, git_commit_author(commit)));
	result.Set("committer", fromSignature(env, git_commit_committer(commit)));
	result.Set("message", fromNullableString(env, git_commit_message(commit)));
	result.Set("summary", fromNullableString(env, git_commit_summary(commit)));
	result.Set("body", fromNullableString(env, git_commit_body(commit)));

	return result;
}

Object fromTreeEntry(const Env &env, const git_tree_entry *entry) {
	Object result = Object::New(env);

	result.Set("name", git_tree_entry_name(entry));
	result.Set("id", fromOid(env, git_tree_entry_id(entry)));
	result.Set("type", std::string(objectTypeName(git_tree_entry_type(entry))));
	result.Set("mode", static_cast<double>(git_tree_entry_filemode(entry)));

	return result;
}

Object fromReference(const Env &env, git_reference *reference) {
	Object result = Object::New(env);

	result.Set("name", git_reference_name(reference));
	result.Set("shorthand", git_reference_shorthand(reference));

	if (git_reference_type(reference) == GIT_REFERENCE_SYMBOLIC) {
		result.Set("type", "symbolic");
		result.Set("target", git_reference_symbolic_target(reference));
	} else {
		result.Set("type", "direct");
		result.Set("target", fromOid(env, git_reference_target(reference)));
	}

	handle::Reference resolved;
	int status = git_reference_resolve(std::out_ptr(resolved), reference);

	if (status == GIT_ENOTFOUND) {
		result.Set("id", env.Null());
		return result;
	}

	check(env, status);
	result.Set("id", fromOid(env, git_reference_target(resolved.get())));

	return result;
}

Object fromBranch(const Env &env, git_reference *reference) {
	Object result = fromReference(env, reference);

	int isHead = git_branch_is_head(reference);
	check(env, isHead);

	result.Set("isHead", isHead == 1);
	result.Set("isRemote", git_reference_is_remote(reference) == 1);

	if (!git_reference_is_branch(reference)) {
		result.Set("upstream", env.Null());
		return result;
	}

	handle::Reference upstream;
	int status = git_branch_upstream(std::out_ptr(upstream), reference);

	if (status == GIT_ENOTFOUND || status == GIT_EINVALIDSPEC) {
		result.Set("upstream", env.Null());
		return result;
	}

	check(env, status);
	result.Set("upstream", git_reference_shorthand(upstream.get()));

	return result;
}

Object fromTag(const Env &env, git_repository *repository, const std::string &name) {
	handle::Reference reference;
	check(env, git_reference_lookup(std::out_ptr(reference), repository, ("refs/tags/" + name).c_str()));

	handle::Reference resolved;
	check(env, git_reference_resolve(std::out_ptr(resolved), reference.get()));

	handle::Object object;
	check(
		env, git_object_lookup(std::out_ptr(object), repository, git_reference_target(resolved.get()), GIT_OBJECT_ANY)
	);

	Object result = Object::New(env);
	result.Set("name", name);
	result.Set("id", fromOid(env, git_object_id(object.get())));

	if (git_object_type(object.get()) != GIT_OBJECT_TAG) {
		result.Set("annotated", false);
		result.Set("target", fromOid(env, git_object_id(object.get())));
		result.Set("message", env.Null());
		result.Set("tagger", env.Null());
		return result;
	}

	git_tag *tag = reinterpret_cast<git_tag *>(object.get());
	const git_signature *tagger = git_tag_tagger(tag);

	result.Set("annotated", true);
	result.Set("target", fromOid(env, git_tag_target_id(tag)));
	result.Set("message", fromNullableString(env, git_tag_message(tag)));
	result.Set("tagger", tagger ? Value(fromSignature(env, tagger)) : env.Null());

	return result;
}

static Value indexStatusName(const Env &env, unsigned int status) {
	if (status & GIT_STATUS_INDEX_NEW)
		return String::New(env, "new");
	if (status & GIT_STATUS_INDEX_MODIFIED)
		return String::New(env, "modified");
	if (status & GIT_STATUS_INDEX_DELETED)
		return String::New(env, "deleted");
	if (status & GIT_STATUS_INDEX_RENAMED)
		return String::New(env, "renamed");
	if (status & GIT_STATUS_INDEX_TYPECHANGE)
		return String::New(env, "typechange");

	return env.Null();
}

static Value workdirStatusName(const Env &env, unsigned int status) {
	if (status & GIT_STATUS_WT_NEW)
		return String::New(env, "new");
	if (status & GIT_STATUS_WT_MODIFIED)
		return String::New(env, "modified");
	if (status & GIT_STATUS_WT_DELETED)
		return String::New(env, "deleted");
	if (status & GIT_STATUS_WT_RENAMED)
		return String::New(env, "renamed");
	if (status & GIT_STATUS_WT_TYPECHANGE)
		return String::New(env, "typechange");
	if (status & GIT_STATUS_WT_UNREADABLE)
		return String::New(env, "unreadable");

	return env.Null();
}

Object fromStatusEntry(const Env &env, const git_status_entry *entry) {
	Object result = Object::New(env);
	unsigned int status = entry->status;

	const char *path =
		entry->index_to_workdir ? entry->index_to_workdir->new_file.path : entry->head_to_index->new_file.path;

	const char *oldPath = nullptr;

	if ((status & GIT_STATUS_INDEX_RENAMED) && entry->head_to_index)
		oldPath = entry->head_to_index->old_file.path;
	else if ((status & GIT_STATUS_WT_RENAMED) && entry->index_to_workdir)
		oldPath = entry->index_to_workdir->old_file.path;

	result.Set("path", path);
	result.Set("oldPath", fromNullableString(env, oldPath));
	result.Set("index", indexStatusName(env, status));
	result.Set("workdir", workdirStatusName(env, status));
	result.Set("ignored", (status & GIT_STATUS_IGNORED) != 0);
	result.Set("conflicted", (status & GIT_STATUS_CONFLICTED) != 0);

	return result;
}

Object fromRemote(const Env &env, git_remote *remote) {
	Object result = Object::New(env);

	result.Set("name", fromNullableString(env, git_remote_name(remote)));
	result.Set("url", fromNullableString(env, git_remote_url(remote)));
	result.Set("pushUrl", fromNullableString(env, git_remote_pushurl(remote)));

	OwnedStrarray fetchRefspecs;
	check(env, git_remote_get_fetch_refspecs(&fetchRefspecs.value, remote));
	result.Set("fetchRefspecs", fromStrings(env, fetchRefspecs.strings()));

	OwnedStrarray pushRefspecs;
	check(env, git_remote_get_push_refspecs(&pushRefspecs.value, remote));
	result.Set("pushRefspecs", fromStrings(env, pushRefspecs.strings()));

	return result;
}

static std::string_view deltaStatusName(git_delta_t status) {
	switch (status) {
		case GIT_DELTA_ADDED: return "added";
		case GIT_DELTA_DELETED: return "deleted";
		case GIT_DELTA_MODIFIED: return "modified";
		case GIT_DELTA_RENAMED: return "renamed";
		case GIT_DELTA_COPIED: return "copied";
		case GIT_DELTA_IGNORED: return "ignored";
		case GIT_DELTA_UNTRACKED: return "untracked";
		case GIT_DELTA_TYPECHANGE: return "typechange";
		case GIT_DELTA_UNREADABLE: return "unreadable";
		case GIT_DELTA_CONFLICTED: return "conflicted";
		default: return "unmodified";
	}
}

Object fromDiff(const Env &env, git_diff *diff, bool includePatch) {
	std::size_t count = git_diff_num_deltas(diff);
	Array files = Array::New(env, count);

	std::size_t totalInsertions = 0;
	std::size_t totalDeletions = 0;

	for (std::size_t i = 0; i < count; i++) {
		handle::Patch patch;
		check(env, git_patch_from_diff(std::out_ptr(patch), diff, i));

		std::size_t insertions = 0;
		std::size_t deletions = 0;

		if (patch)
			check(env, git_patch_line_stats(nullptr, &insertions, &deletions, patch.get()));

		const git_diff_delta *delta = patch ? git_patch_get_delta(patch.get()) : git_diff_get_delta(diff, i);

		Object file = Object::New(env);
		file.Set("status", std::string(deltaStatusName(delta->status)));
		file.Set("oldPath", delta->old_file.path);
		file.Set("newPath", delta->new_file.path);
		file.Set("oldId", fromOid(env, &delta->old_file.id));
		file.Set("newId", fromOid(env, &delta->new_file.id));
		file.Set("binary", (delta->flags & GIT_DIFF_FLAG_BINARY) != 0);
		file.Set("insertions", static_cast<double>(insertions));
		file.Set("deletions", static_cast<double>(deletions));
		files.Set(i, file);

		totalInsertions += insertions;
		totalDeletions += deletions;
	}

	Object result = Object::New(env);
	result.Set("files", files);
	result.Set("insertions", static_cast<double>(totalInsertions));
	result.Set("deletions", static_cast<double>(totalDeletions));

	if (!includePatch) {
		result.Set("patch", env.Null());
		return result;
	}

	Buf text;
	check(env, git_diff_to_buf(&text.value, diff, GIT_DIFF_FORMAT_PATCH));
	result.Set("patch", text.string());

	return result;
}
