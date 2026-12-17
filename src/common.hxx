#pragma once

#include <git2.h>
#include <napi.h>
#include <napi-schema.hxx>

#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace Napi;

namespace s = schema;

template <auto Function> struct Deleter {
	template <typename T> void operator()(T *value) const {
		Function(value);
	}
};

/** Owned libgit2 handles, freed when they go out of scope. */
namespace handle {
using AnnotatedCommit = std::unique_ptr<git_annotated_commit, Deleter<git_annotated_commit_free>>;
using Blame = std::unique_ptr<git_blame, Deleter<git_blame_free>>;
using BranchIterator = std::unique_ptr<git_branch_iterator, Deleter<git_branch_iterator_free>>;
using Config = std::unique_ptr<git_config, Deleter<git_config_free>>;
using Credential = std::unique_ptr<git_credential, Deleter<git_credential_free>>;
using Diff = std::unique_ptr<git_diff, Deleter<git_diff_free>>;
using Index = std::unique_ptr<git_index, Deleter<git_index_free>>;
using IndexConflictIterator = std::unique_ptr<git_index_conflict_iterator, Deleter<git_index_conflict_iterator_free>>;
using Object = std::unique_ptr<git_object, Deleter<git_object_free>>;
using Patch = std::unique_ptr<git_patch, Deleter<git_patch_free>>;
using Rebase = std::unique_ptr<git_rebase, Deleter<git_rebase_free>>;
using Reference = std::unique_ptr<git_reference, Deleter<git_reference_free>>;
using Reflog = std::unique_ptr<git_reflog, Deleter<git_reflog_free>>;
using ReferenceIterator = std::unique_ptr<git_reference_iterator, Deleter<git_reference_iterator_free>>;
using Remote = std::unique_ptr<git_remote, Deleter<git_remote_free>>;
using Repository = std::unique_ptr<git_repository, Deleter<git_repository_free>>;
using Revwalk = std::unique_ptr<git_revwalk, Deleter<git_revwalk_free>>;
using Signature = std::unique_ptr<git_signature, Deleter<git_signature_free>>;
using StatusList = std::unique_ptr<git_status_list, Deleter<git_status_list_free>>;
using Submodule = std::unique_ptr<git_submodule, Deleter<git_submodule_free>>;
using Transaction = std::unique_ptr<git_transaction, Deleter<git_transaction_free>>;
using Worktree = std::unique_ptr<git_worktree, Deleter<git_worktree_free>>;
} // namespace handle

/** A `git_buf` that is disposed when it goes out of scope. */
struct Buf {
	git_buf value = GIT_BUF_INIT;

	Buf() = default;
	Buf(const Buf &) = delete;
	Buf &operator=(const Buf &) = delete;

	~Buf() {
		git_buf_dispose(&value);
	}

	std::string string() const {
		return value.ptr ? std::string(value.ptr, value.size) : std::string();
	}
};

/** A `git_strarray` filled by libgit2, disposed when it goes out of scope. */
struct OwnedStrarray {
	git_strarray value = {nullptr, 0};

	OwnedStrarray() = default;
	OwnedStrarray(const OwnedStrarray &) = delete;
	OwnedStrarray &operator=(const OwnedStrarray &) = delete;

	~OwnedStrarray() {
		git_strarray_dispose(&value);
	}

	std::vector<std::string> strings() const;
};

/** A `git_strarray` view over strings it owns. */
class StringArray {
  public:
	explicit StringArray(std::vector<std::string> strings);
	StringArray(const StringArray &) = delete;
	StringArray &operator=(const StringArray &) = delete;

	const git_strarray *get() const {
		return &array;
	}

	bool empty() const {
		return array.count == 0;
	}

  private:
	std::vector<std::string> strings;
	std::vector<char *> pointers;
	git_strarray array;
};

/** A libgit2 error copied out of the thread it happened on. */
struct GitFailure {
	int code;
	std::string message;
	int errorClass;
};

/** Copies the calling thread's last libgit2 error, for a call that returned `code`. */
GitFailure captureFailure(int code);

Error createError(const Env &env, const GitFailure &failure);

/** Throws the last libgit2 error as a JS `Error` when `result` is negative. */
void check(const Env &env, int result);

/** The repository's index, reloaded if another handle or process changed it on disk. */
handle::Index repositoryIndex(const Env &env, git_repository *repository);

/** The paths with conflicts in `index`. */
std::vector<std::string> conflictPaths(const Env &env, git_index *index);

std::string oidString(const git_oid *oid);

/** A non-negative integer that fits the `int` counts libgit2 takes. */
constexpr auto CountSchema = s::integer<unsigned int>().max(0x7fffffff);

/** Resolves a revision spec, peeling it to `type` unless `type` is `GIT_OBJECT_ANY`. */
handle::Object resolveObject(const Env &env, git_repository *repository, const std::string &spec, git_object_t type);

/** Formats a commit or tag message like `git commit`, throwing if it is empty. */
std::string prettifyMessage(const Env &env, const std::string &message);

/** Parses a full object id, or null as the zero id for a reference that must not exist. */
class ExpectedIdSchema : public s::Schema<ExpectedIdSchema, git_oid> {
  public:
	git_oid parseValue(const Value &value, const s::ParseContext &context) const;
};

/** Expected ids of references by full name, where a zero id means the reference must not exist. */
using Expectations = std::map<std::string, git_oid>;
