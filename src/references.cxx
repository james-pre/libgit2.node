#include "repository.hxx"

#include "js-data.hxx"

#include <git2/sys/errors.h>

struct BranchesOptions {
	[[= s::enumeration(
		s::choice("local", GIT_BRANCH_LOCAL),
		s::choice("remote", GIT_BRANCH_REMOTE),
		s::choice("all", GIT_BRANCH_ALL)
	)]] git_branch_t type = GIT_BRANCH_LOCAL;
};

struct CreateBranchOptions {
	[[= s::boolean().defaultTo(false)]] bool force;
};

struct RenameBranchOptions {
	[[= s::boolean().defaultTo(false)]] bool force;
};

struct TagOptions {
	[[= s::string().optional()]] std::optional<std::string> message;
	[[= s::object<SignatureInit>().optional()]] std::optional<SignatureInit> tagger;
	[[= s::boolean().defaultTo(false)]] bool force;
};

struct SetReferenceOptions {
	[[= ExpectedIdSchema()]] std::optional<git_oid> expect = std::nullopt;
	[[= s::string().optional()]] std::optional<std::string> message;
};

struct DeleteReferenceOptions {
	[[= ExpectedIdSchema()]] std::optional<git_oid> expect = std::nullopt;
};

static handle::Reference lookupBranch(const Env &env, git_repository *repository, const std::string &name) {
	handle::Reference branch;
	check(env, git_branch_lookup(std::out_ptr(branch), repository, name.c_str(), GIT_BRANCH_LOCAL));
	return branch;
}

Value Repository::head(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	handle::Reference head;
	int result = git_repository_head(std::out_ptr(head), get(env));

	if (result == GIT_EUNBORNBRANCH || result == GIT_ENOTFOUND)
		return env.Null();

	check(env, result);
	return fromReference(env, head.get());
}

Value Repository::getReference(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());

	handle::Reference reference;
	int result = git_reference_lookup(std::out_ptr(reference), get(env), name.c_str());

	if (result == GIT_ENOTFOUND || result == GIT_EINVALIDSPEC)
		result = git_reference_dwim(std::out_ptr(reference), get(env), name.c_str());

	if (result == GIT_ENOTFOUND)
		return env.Null();

	check(env, result);
	return fromReference(env, reference.get());
}

Value Repository::references(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::optional<std::string> glob = s::argument(info, 0, "glob", s::string().optional());

	handle::ReferenceIterator iterator;

	if (glob)
		check(env, git_reference_iterator_glob_new(std::out_ptr(iterator), repository, glob->c_str()));
	else
		check(env, git_reference_iterator_new(std::out_ptr(iterator), repository));

	Array result = Array::New(env);

	while (true) {
		handle::Reference reference;
		int status = git_reference_next(std::out_ptr(reference), iterator.get());

		if (status == GIT_ITEROVER)
			break;

		check(env, status);
		result.Set(result.Length(), fromReference(env, reference.get()));
	}

	return result;
}

Value Repository::setReference(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string name = s::argument(info, 0, "name", s::string());
	std::string target = s::argument(info, 1, "target", s::string());
	SetReferenceOptions options = s::argument(info, 2, s::object<SetReferenceOptions>().orEmpty());

	handle::Object object = resolveObject(env, repository, target, GIT_OBJECT_ANY);
	const git_oid *id = git_object_id(object.get());
	const char *message = options.message ? options.message->c_str() : nullptr;

	handle::Reference reference;

	if (!options.expect)
		check(env, git_reference_create(std::out_ptr(reference), repository, name.c_str(), id, 1, message));
	else if (git_oid_is_zero(&*options.expect))
		check(env, git_reference_create(std::out_ptr(reference), repository, name.c_str(), id, 0, message));
	else
		check(
			env,
			git_reference_create_matching(
				std::out_ptr(reference), repository, name.c_str(), id, 1, &*options.expect, message
			)
		);

	return fromReference(env, reference.get());
}

[[noreturn]] static void throwModified(const Env &env, const std::string &name) {
	git_error_set_str(GIT_ERROR_REFERENCE, ("reference '" + name + "' is not at the expected id").c_str());
	check(env, GIT_EMODIFIED);
	std::unreachable();
}

Value Repository::deleteReference(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());
	DeleteReferenceOptions options = s::argument(info, 1, s::object<DeleteReferenceOptions>().orEmpty());

	handle::Reference reference;
	int result = git_reference_lookup(std::out_ptr(reference), get(env), name.c_str());

	if (result == GIT_ENOTFOUND) {
		if (options.expect && !git_oid_is_zero(&*options.expect))
			throwModified(env, name);

		return Boolean::New(env, false);
	}

	check(env, result);

	if (options.expect) {
		const git_oid *current = git_reference_target(reference.get());

		if (!current || !git_oid_equal(current, &*options.expect))
			throwModified(env, name);
	}

	check(env, git_reference_delete(reference.get()));
	return Boolean::New(env, true);
}

Value Repository::branches(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	BranchesOptions options = s::argument(info, 0, s::object<BranchesOptions>().orEmpty());
	handle::BranchIterator iterator;
	check(env, git_branch_iterator_new(std::out_ptr(iterator), get(env), options.type));

	Array result = Array::New(env);

	while (true) {
		handle::Reference reference;
		git_branch_t branchType;
		int status = git_branch_next(std::out_ptr(reference), &branchType, iterator.get());

		if (status == GIT_ITEROVER)
			break;

		check(env, status);
		result.Set(result.Length(), fromBranch(env, reference.get()));
	}

	return result;
}

Value Repository::createBranch(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string name = s::argument(info, 0, "name", s::string());
	std::string target = s::argument(info, 1, "target", s::string().optional()).value_or("HEAD");
	CreateBranchOptions options = s::argument(info, 2, s::object<CreateBranchOptions>().orEmpty());

	handle::Object commit = resolveObject(env, repository, target, GIT_OBJECT_COMMIT);

	handle::Reference branch;
	check(
		env,
		git_branch_create(
			std::out_ptr(branch), repository, name.c_str(), reinterpret_cast<git_commit *>(commit.get()), options.force
		)
	);

	return fromBranch(env, branch.get());
}

Value Repository::deleteBranch(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());

	handle::Reference branch = lookupBranch(env, get(env), name);
	check(env, git_branch_delete(branch.get()));

	return env.Undefined();
}

Value Repository::renameBranch(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());
	std::string newName = s::argument(info, 1, "newName", s::string());
	RenameBranchOptions options = s::argument(info, 2, s::object<RenameBranchOptions>().orEmpty());

	handle::Reference branch = lookupBranch(env, get(env), name);

	handle::Reference renamed;
	check(env, git_branch_move(std::out_ptr(renamed), branch.get(), newName.c_str(), options.force));

	return fromBranch(env, renamed.get());
}

Value Repository::setUpstream(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "branch", s::string());
	std::optional<std::string> upstream = s::argument(info, 1, "upstream", s::string().optional());

	handle::Reference branch = lookupBranch(env, get(env), name);
	check(env, git_branch_set_upstream(branch.get(), upstream ? upstream->c_str() : nullptr));

	return env.Undefined();
}

Value Repository::tags(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string pattern = s::argument(info, 0, "pattern", s::string().optional()).value_or("*");

	OwnedStrarray names;
	check(env, git_tag_list_match(&names.value, pattern.c_str(), repository));

	Array result = Array::New(env, names.value.count);

	for (std::size_t i = 0; i < names.value.count; i++)
		result.Set(i, fromTag(env, repository, names.value.strings[i]));

	return result;
}

Value Repository::createTag(const CallbackInfo &info) {
	Napi::Env env = info.Env();
	git_repository *repository = get(env);

	std::string name = s::argument(info, 0, "name", s::string());
	std::string target = s::argument(info, 1, "target", s::string().optional()).value_or("HEAD");
	TagOptions options = s::argument(info, 2, s::object<TagOptions>().orEmpty());

	handle::Object object = resolveObject(env, repository, target, GIT_OBJECT_ANY);
	git_oid id;

	if (!options.message) {
		if (options.tagger)
			throw TypeError::New(env, "TagOptions.tagger requires TagOptions.message");

		check(env, git_tag_create_lightweight(&id, repository, name.c_str(), object.get(), options.force));
		return fromTag(env, repository, name);
	}

	handle::Signature tagger = createSignature(env, repository, options.tagger);
	std::string message = prettifyMessage(env, *options.message);

	check(
		env, git_tag_create(&id, repository, name.c_str(), object.get(), tagger.get(), message.c_str(), options.force)
	);

	return fromTag(env, repository, name);
}

Value Repository::deleteTag(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	std::string name = s::argument(info, 0, "name", s::string());
	check(env, git_tag_delete(get(env), name.c_str()));

	return env.Undefined();
}
