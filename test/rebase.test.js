import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { suite, test } from 'node:test';
import { author, commitFiles, createRepository, git, writeFile } from './helpers.js';

/**
 * Creates `main` and `feature` branches that diverge from a shared base commit
 */
function diverged(ours, theirs) {
	const created = createRepository();
	const { repository } = created;
	const base = commitFiles(repository, { 'base.txt': 'base\n' }, 'Base');
	repository.createBranch('feature');

	const main = commitFiles(repository, ours, 'Main');

	repository.checkout('feature');
	const feature = Object.entries(theirs).map(([path, content], i) =>
		commitFiles(repository, { [path]: content }, `Feature ${i + 1}`)
	);

	return { ...created, base, main, feature };
}

suite('rebase', () => {
	test('replays commits onto upstream', () => {
		const { path, repository, main, feature } = diverged(
			{ 'main.txt': 'main\n' },
			{ 'a.txt': 'a\n', 'b.txt': 'b\n' }
		);

		const result = repository.rebase('main');

		assert.equal(result.status, 'completed');
		assert.equal(result.commits.length, 2);
		assert.deepEqual(result.conflicts, []);
		assert.equal(repository.head().name, 'refs/heads/feature');
		assert.equal(repository.revparse('feature'), result.commits[1]);
		assert.equal(repository.revparse('feature~2'), main.id);
		assert.deepEqual(
			repository.log({ from: ['feature'], limit: 2, order: 'topological' }).map(commit => commit.summary),
			['Feature 2', 'Feature 1']
		);
		assert.deepEqual(repository.getCommit('feature').author, feature[1].author);
		assert.equal(repository.state, 'none');
		assert.equal(git(path, 'status', '--porcelain'), '');
		git(path, 'fsck', '--strict');
	});

	test('skips commits already in upstream', () => {
		const { repository } = diverged({ 'same.txt': 'same\n' }, { 'same.txt': 'same\n', 'other.txt': 'other\n' });

		const result = repository.rebase('main');
		assert.equal(result.status, 'completed');
		assert.equal(result.commits.length, 1);
		assert.equal(repository.getCommit('feature').summary, 'Feature 2');
	});

	test('rebases another branch and onto another base', () => {
		const { repository, base, main } = diverged({ 'main.txt': 'main\n' }, { 'a.txt': 'a\n' });
		repository.checkout('main');

		const result = repository.rebase('main', { branch: 'feature' });
		assert.equal(result.status, 'completed');
		assert.equal(repository.head().name, 'refs/heads/feature');
		assert.equal(repository.revparse('feature~1'), main.id);

		repository.createBranch('fresh', base.id);
		repository.rebase('main', { onto: 'fresh' });
		assert.equal(repository.revparse('feature~1'), base.id);
	});

	test('stops at conflicts and continues once they are resolved', () => {
		const { path, repository } = diverged(
			{ 'base.txt': 'main\n' },
			{ 'base.txt': 'feature\n', 'after.txt': 'after\n' }
		);

		const stopped = repository.rebase('main');
		assert.deepEqual(stopped, { status: 'conflicted', commits: [], conflicts: ['base.txt'] });
		assert.equal(repository.state, 'rebase-merge');

		const unresolved = repository.continueRebase();
		assert.equal(unresolved.status, 'conflicted');

		writeFile(path, 'base.txt', 'resolved\n');
		repository.add(['base.txt']);

		const continued = repository.continueRebase({ committer: author });
		assert.equal(continued.status, 'completed');
		assert.equal(continued.commits.length, 2);
		assert.equal(repository.state, 'none');
		assert.equal(repository.head().name, 'refs/heads/feature');
		assert.equal(repository.readBlob('feature~1:base.txt').toString(), 'resolved\n');
		assert.deepEqual(repository.getCommit('feature').committer, author);

		assert.throws(() => repository.continueRebase(), { message: 'No rebase is in progress' });
	});

	test('abort restores the branch', () => {
		const { path, repository, feature } = diverged({ 'base.txt': 'main\n' }, { 'base.txt': 'feature\n' });

		assert.equal(repository.rebase('main').status, 'conflicted');
		repository.abortRebase();

		assert.equal(repository.state, 'none');
		assert.equal(repository.head().name, 'refs/heads/feature');
		assert.equal(repository.revparse('HEAD'), feature[0].id);
		assert.equal(readFileSync(join(path, 'base.txt'), 'utf8'), 'feature\n');
		assert.throws(() => repository.abortRebase(), { message: 'No rebase is in progress' });
	});
});

suite('cherry-pick', () => {
	test('commits the change with the original author and message', () => {
		const { repository, main, feature } = diverged({ 'main.txt': 'main\n' }, { 'a.txt': 'a\n', 'b.txt': 'b\n' });
		repository.checkout('main');

		const { commit, conflicts } = repository.cherryPick(feature[1].id, { committer: author });

		assert.deepEqual(conflicts, []);
		assert.deepEqual(commit.parents, [main.id]);
		assert.equal(commit.message, feature[1].message);
		assert.deepEqual(commit.author, feature[1].author);
		assert.deepEqual(commit.committer, author);
		assert.equal(repository.revparse('main'), commit.id);
		assert.equal(repository.readBlob('HEAD:b.txt').toString(), 'b\n');
		assert.equal(repository.state, 'none');
	});

	test('leaves conflicts for commit', () => {
		const { path, repository, feature } = diverged({ 'base.txt': 'main\n' }, { 'base.txt': 'feature\n' });
		repository.checkout('main');

		assert.deepEqual(repository.cherryPick(feature[0].id), { commit: null, conflicts: ['base.txt'] });
		assert.equal(repository.state, 'cherry-pick');

		writeFile(path, 'base.txt', 'resolved\n');
		repository.add(['base.txt']);
		repository.commit({ message: 'Picked' });
		assert.equal(repository.state, 'none');
	});

	test('without committing', () => {
		const { repository, feature } = diverged({ 'main.txt': 'main\n' }, { 'a.txt': 'a\n' });
		repository.checkout('main');

		assert.deepEqual(repository.cherryPick(feature[0].id, { commit: false }), { commit: null, conflicts: [] });
		assert.deepEqual(
			repository.status().map(entry => [entry.path, entry.index]),
			[['a.txt', 'new']]
		);
	});

	test('merge commits need a mainline', () => {
		const { repository } = diverged({ 'main.txt': 'main\n' }, { 'a.txt': 'a\n' });
		repository.checkout('main');
		repository.merge('feature');
		const merge = repository.commit({ message: 'Merge feature' });

		repository.createBranch('picker', 'HEAD~1');
		repository.checkout('picker');

		assert.throws(() => repository.cherryPick(merge.id), { errorClass: 'cherrypick' });
		assert.equal(repository.cherryPick(merge.id, { mainline: 1 }).commit.summary, 'Merge feature');
		assert.equal(repository.readBlob('HEAD:a.txt').toString(), 'a\n');
	});
});
