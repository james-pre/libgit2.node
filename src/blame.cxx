#include "repository.hxx"

#include "js-data.hxx"

struct BlameOptions {
	[[= s::string().optional()]] std::optional<std::string> from;
	[[= s::string().optional()]] std::optional<std::string> to;
	[[= CountSchema.min(1).optional()]] std::optional<unsigned int> startLine;
	[[= CountSchema.min(1).optional()]] std::optional<unsigned int> endLine;
	[[= s::boolean().defaultTo(false)]] bool firstParent;
	[[= s::boolean().defaultTo(false)]] bool ignoreWhitespace;
	[[= s::boolean().defaultTo(false)]] bool useMailmap;
};

struct BlameHunk {
	std::size_t lines;
	std::size_t startLine;
	git_oid commit;
	std::optional<SignatureData> author;
	std::optional<SignatureData> committer;
	std::size_t originalStartLine;
	git_oid originalCommit;
	std::string originalPath;
	std::optional<SignatureData> originalAuthor;
	std::optional<SignatureData> originalCommitter;
	bool boundary;
};

static int resolveCommitId(git_repository *repository, const std::string &spec, git_oid &id) {
	handle::Object object;
	int result = git_revparse_single(std::out_ptr(object), repository, spec.c_str());

	handle::Object commit;

	if (result >= 0)
		result = git_object_peel(std::out_ptr(commit), object.get(), GIT_OBJECT_COMMIT);

	if (result >= 0)
		git_oid_cpy(&id, git_object_id(commit.get()));

	return result;
}

Value Repository::blame(const CallbackInfo &info) {
	Napi::Env env = info.Env();

	return settle(env, [&] {
		std::string path = s::argument(info, 0, "path", s::string());
		BlameOptions options = s::argument(info, 1, s::object<BlameOptions>().orEmpty());

		auto hunks = std::make_shared<std::vector<BlameHunk>>();

		return GitTask::start(
			env,
			[location = location(env), path, options, hunks] {
				handle::Repository repository;
				int result = location.open(repository);

				if (result < 0)
					return result;

				git_blame_options blameOptions = GIT_BLAME_OPTIONS_INIT;

				if (options.firstParent)
					blameOptions.flags |= GIT_BLAME_FIRST_PARENT;

				if (options.ignoreWhitespace)
					blameOptions.flags |= GIT_BLAME_IGNORE_WHITESPACE;

				if (options.useMailmap)
					blameOptions.flags |= GIT_BLAME_USE_MAILMAP;

				if (options.startLine)
					blameOptions.min_line = *options.startLine;

				if (options.endLine)
					blameOptions.max_line = *options.endLine;

				if (options.from &&
					(result = resolveCommitId(repository.get(), *options.from, blameOptions.newest_commit)) < 0)
					return result;

				if (options.to &&
					(result = resolveCommitId(repository.get(), *options.to, blameOptions.oldest_commit)) < 0)
					return result;

				handle::Blame blame;
				result = git_blame_file(std::out_ptr(blame), repository.get(), path.c_str(), &blameOptions);

				if (result < 0)
					return result;

				std::size_t count = git_blame_hunkcount(blame.get());
				hunks->reserve(count);

				for (std::size_t i = 0; i < count; i++) {
					const git_blame_hunk *hunk = git_blame_hunk_byindex(blame.get(), i);

					hunks->push_back({
						hunk->lines_in_hunk,
						hunk->final_start_line_number,
						hunk->final_commit_id,
						copySignature(hunk->final_signature),
						copySignature(hunk->final_committer),
						hunk->orig_start_line_number,
						hunk->orig_commit_id,
						hunk->orig_path ? hunk->orig_path : "",
						copySignature(hunk->orig_signature),
						copySignature(hunk->orig_committer),
						hunk->boundary != 0,
					});
				}

				return 0;
			},
			[hunks](const Napi::Env &env) -> Napi::Value {
				Array result = Array::New(env, hunks->size());

				for (std::size_t i = 0; i < hunks->size(); i++) {
					const BlameHunk &hunk = (*hunks)[i];
					Object entry = Object::New(env);

					entry.Set("lines", static_cast<double>(hunk.lines));
					entry.Set("startLine", static_cast<double>(hunk.startLine));
					entry.Set("commit", fromOid(env, &hunk.commit));
					entry.Set("author", fromSignatureData(env, hunk.author));
					entry.Set("committer", fromSignatureData(env, hunk.committer));
					entry.Set("originalStartLine", static_cast<double>(hunk.originalStartLine));
					entry.Set("originalCommit", fromOid(env, &hunk.originalCommit));
					entry.Set("originalPath", hunk.originalPath);
					entry.Set("originalAuthor", fromSignatureData(env, hunk.originalAuthor));
					entry.Set("originalCommitter", fromSignatureData(env, hunk.originalCommitter));
					entry.Set("boundary", hunk.boundary);

					result.Set(i, entry);
				}

				return result;
			}
		);
	});
}
