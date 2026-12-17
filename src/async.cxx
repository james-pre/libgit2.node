#include "async.hxx"

#include "callbacks.hxx"

int RepositoryLocation::open(handle::Repository &repository) const {
	return git_repository_open_ext(
		std::out_ptr(repository), path.c_str(), flags | GIT_REPOSITORY_OPEN_NO_SEARCH, nullptr
	);
}

Promise GitTask::start(const Napi::Env &env, Run run, Resolve resolve, std::unique_ptr<RemoteCallbacks> callbacks) {
	GitTask *task = new GitTask(env, std::move(run), std::move(resolve), std::move(callbacks));
	Promise promise = task->deferred.Promise();
	task->Queue();
	return promise;
}

GitTask::GitTask(const Napi::Env &env, Run run, Resolve resolve, std::unique_ptr<RemoteCallbacks> callbacks)
	: AsyncWorker(env, "libgit2.node"), deferred(Promise::Deferred::New(env)), run(std::move(run)),
	  resolve(std::move(resolve)), callbacks(std::move(callbacks)) {
}

GitTask::~GitTask() = default;

void GitTask::Execute() {
	git_libgit2_init();

	try {
		int result = run();

		if (result < 0)
			failure = captureFailure(result);
	} catch (const std::exception &thrown) {
		failure = GitFailure{GIT_ERROR, thrown.what(), GIT_ERROR_NONE};
	}

	if (callbacks)
		callbacks->flush();

	git_libgit2_shutdown();
}

void GitTask::OnOK() {
	Napi::Env env = Env();
	HandleScope scope(env);

	if (callbacks)
		callbacks->release();

	try {
		if (callbacks)
			callbacks->rethrow();

		if (callbacks)
			callbacks->checkRejections(env);

		if (failure)
			throw createError(env, *failure);

		deferred.Resolve(resolve(env));
	} catch (const Error &error) {
		deferred.Reject(error.Value());
	} catch (const std::exception &thrown) {
		deferred.Reject(Error::New(env, thrown.what()).Value());
	}
}

void GitTask::OnError(const Error &error) {
	if (callbacks)
		callbacks->release();

	deferred.Reject(error.Value());
}
