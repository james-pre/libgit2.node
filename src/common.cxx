#include "common.hxx"

void check(const Env &env, int result) {
	if (result >= 0)
		return;

	const git_error *last = git_error_last();

	Error error = Error::New(env, last && last->message ? last->message : "Unknown libgit2 error");
	error.Set("code", Number::New(env, result));

	if (last)
		error.Set("errorClass", Number::New(env, last->klass));

	throw error;
}
