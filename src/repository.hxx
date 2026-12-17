#pragma once

#include "common.hxx"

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

	/** The open repository, throwing if it was closed. */
	git_repository *get(const Napi::Env &env) const;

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
	Napi::Value close(const CallbackInfo &info);

	Napi::Value revparse(const CallbackInfo &info);
	Napi::Value getCommit(const CallbackInfo &info);
	Napi::Value log(const CallbackInfo &info);
	Napi::Value getTree(const CallbackInfo &info);
	Napi::Value readBlob(const CallbackInfo &info);

	Napi::Value head(const CallbackInfo &info);
	Napi::Value getReference(const CallbackInfo &info);
	Napi::Value references(const CallbackInfo &info);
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
};
