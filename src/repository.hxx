#pragma once

#include "async.hxx"

/** Holds one libgit2 init reference for as long as it lives. */
struct LibraryReference {
	LibraryReference() {
		git_libgit2_init();
	}

	LibraryReference(const LibraryReference &) = delete;
	LibraryReference &operator=(const LibraryReference &) = delete;

	~LibraryReference() {
		git_libgit2_shutdown();
	}
};

class Repository final : public ObjectWrap<Repository> {
  public:
	static void Init(const Napi::Env &env, Object &exports);

	/** Wraps an open repository in a new JS `Repository`. */
	static Object wrap(const Napi::Env &env, handle::Repository repository);

	Repository(const CallbackInfo &info);

  private:
	LibraryReference library;
	handle::Repository repository;
	unsigned int openFlags = 0;

	/** The open repository, throwing if it was closed. */
	git_repository *get(const Napi::Env &env) const;

	/** Where async work reopens this repository. */
	RepositoryLocation location(const Napi::Env &env) const;

	static Napi::Value initialize(const CallbackInfo &info);
	static Napi::Value clone(const CallbackInfo &info);
	static Napi::Value discover(const CallbackInfo &info);

	Napi::Value getPath(const CallbackInfo &info);
	Napi::Value getWorkdir(const CallbackInfo &info);
	Napi::Value getIsBare(const CallbackInfo &info);
	Napi::Value getIsEmpty(const CallbackInfo &info);
	Napi::Value getIsHeadDetached(const CallbackInfo &info);
	Napi::Value getIsHeadUnborn(const CallbackInfo &info);
	Napi::Value getState(const CallbackInfo &info);
	Napi::Value getIsWorktree(const CallbackInfo &info);
	Napi::Value close(const CallbackInfo &info);

	Napi::Value revparse(const CallbackInfo &info);
	Napi::Value getCommit(const CallbackInfo &info);
	Napi::Value log(const CallbackInfo &info);
	Napi::Value isAncestor(const CallbackInfo &info);
	Napi::Value getTree(const CallbackInfo &info);
	Napi::Value readBlob(const CallbackInfo &info);

	Napi::Value head(const CallbackInfo &info);
	Napi::Value getReference(const CallbackInfo &info);
	Napi::Value references(const CallbackInfo &info);
	Napi::Value setReference(const CallbackInfo &info);
	Napi::Value deleteReference(const CallbackInfo &info);
	Napi::Value branches(const CallbackInfo &info);
	Napi::Value createBranch(const CallbackInfo &info);
	Napi::Value deleteBranch(const CallbackInfo &info);
	Napi::Value renameBranch(const CallbackInfo &info);
	Napi::Value setUpstream(const CallbackInfo &info);
	Napi::Value tags(const CallbackInfo &info);
	Napi::Value createTag(const CallbackInfo &info);
	Napi::Value deleteTag(const CallbackInfo &info);

	Napi::Value status(const CallbackInfo &info);
	Napi::Value add(const CallbackInfo &info);
	Napi::Value unstage(const CallbackInfo &info);
	Napi::Value commit(const CallbackInfo &info);
	Napi::Value checkout(const CallbackInfo &info);
	Napi::Value reset(const CallbackInfo &info);
	Napi::Value merge(const CallbackInfo &info);
	Napi::Value diff(const CallbackInfo &info);

	Napi::Value remotes(const CallbackInfo &info);
	Napi::Value getRemote(const CallbackInfo &info);
	Napi::Value createRemote(const CallbackInfo &info);
	Napi::Value deleteRemote(const CallbackInfo &info);
	Napi::Value setRemoteUrl(const CallbackInfo &info);
	Napi::Value fetch(const CallbackInfo &info);
	Napi::Value push(const CallbackInfo &info);

	Napi::Value getConfig(const CallbackInfo &info);
	Napi::Value setConfig(const CallbackInfo &info);
	Napi::Value deleteConfig(const CallbackInfo &info);
	Napi::Value defaultSignature(const CallbackInfo &info);

	Napi::Value stash(const CallbackInfo &info);
	Napi::Value stashes(const CallbackInfo &info);
	Napi::Value applyStash(const CallbackInfo &info);
	Napi::Value popStash(const CallbackInfo &info);
	Napi::Value dropStash(const CallbackInfo &info);

	Napi::Value blame(const CallbackInfo &info);

	Napi::Value rebase(const CallbackInfo &info);
	Napi::Value continueRebase(const CallbackInfo &info);
	Napi::Value abortRebase(const CallbackInfo &info);
	Napi::Value cherryPick(const CallbackInfo &info);

	Napi::Value submodules(const CallbackInfo &info);
	Napi::Value getSubmodule(const CallbackInfo &info);
	Napi::Value addSubmodule(const CallbackInfo &info);
	Napi::Value initSubmodule(const CallbackInfo &info);
	Napi::Value syncSubmodule(const CallbackInfo &info);
	Napi::Value updateSubmodule(const CallbackInfo &info);
	Napi::Value openSubmodule(const CallbackInfo &info);

	Napi::Value worktrees(const CallbackInfo &info);
	Napi::Value getWorktree(const CallbackInfo &info);
	Napi::Value addWorktree(const CallbackInfo &info);
	Napi::Value lockWorktree(const CallbackInfo &info);
	Napi::Value unlockWorktree(const CallbackInfo &info);
	Napi::Value pruneWorktree(const CallbackInfo &info);
	Napi::Value openWorktree(const CallbackInfo &info);
};
