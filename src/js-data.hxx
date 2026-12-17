#pragma once

#include "common.hxx"

#include <chrono>

struct SignatureInit {
	[[= s::string()]] std::string name;
	[[= s::string()]] std::string email;
	[[= s::date().optional()]] std::optional<std::chrono::sys_time<std::chrono::milliseconds>> time;
	/** Offset from UTC in minutes. */
	[[= s::integer<int>().optional()]] std::optional<int> offset;
};

/** Creates a signature from `init`, or the repository's default signature when `init` is missing. */
handle::Signature createSignature(const Env &env, git_repository *repository, const std::optional<SignatureInit> &init);

/** The repository's default signature, or null when `user.name` or `user.email` is not configured. */
handle::Signature defaultSignature(const Env &env, git_repository *repository);

Value fromNullableString(const Env &env, const char *value);
Array fromStrings(const Env &env, const std::vector<std::string> &strings);
Value fromOid(const Env &env, const git_oid *oid);

std::string_view objectTypeName(git_object_t type);
std::string_view repositoryStateName(int state);

Object fromSignature(const Env &env, const git_signature *signature);
Object fromCommit(const Env &env, git_commit *commit);
Object fromTreeEntry(const Env &env, const git_tree_entry *entry);
Object fromReference(const Env &env, git_reference *reference);
Object fromBranch(const Env &env, git_reference *reference);
Object fromTag(const Env &env, git_repository *repository, const std::string &name);
Object fromStatusEntry(const Env &env, const git_status_entry *entry);
Object fromRemote(const Env &env, git_remote *remote);
Object fromDiff(const Env &env, git_diff *diff, bool includePatch);
