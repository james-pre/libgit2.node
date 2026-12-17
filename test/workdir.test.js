import assert from 'node:assert/strict';
import { existsSync, readFileSync, renameSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { suite, test } from 'node:test';
import { commitFiles, createRepository, git, writeFile } from './helpers.js';

const statusOf = (repository, options) =>
	Object.fromEntries(repository.status(options).map(entry => [entry.path, [entry.index, entry.workdir]]));

suite('status', () => {
	test('reports index and working directory changes', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { 'modified.txt': 'a\n', 'deleted.txt': 'a\n', 'staged.txt': 'a\n' });

		writeFile(path, 'modified.txt', 'b\n');
		rmSync(join(path, 'deleted.txt'));
		writeFile(path, 'staged.txt', 'b\n');
		writeFile(path, 'new/untracked.txt', 'a\n');
		writeFile(path, 'added.txt', 'a\n');
		repository.add(['staged.txt', 'added.txt']);
		writeFile(path, 'staged.txt', 'c\n');

		assert.deepEqual(statusOf(repository), {
			'added.txt': ['new', null],
			'deleted.txt': [null, 'deleted'],
			'modified.txt': [null, 'modified'],
			'new/untracked.txt': [null, 'new'],
			'staged.txt': ['modified', 'modified'],
		});

		assert.deepEqual(Object.keys(statusOf(repository, { untracked: false })).includes('new/untracked.txt'), false);
		assert.deepEqual(Object.keys(statusOf(repository, { paths: ['*.txt'] })).length, 5);
		assert.deepEqual(Object.keys(statusOf(repository, { paths: ['new'] })), ['new/untracked.txt']);
	});

	test('ignored files and renames', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { '.gitignore': '*.log\n', 'old.txt': 'content that is long enough to match\n' });

		writeFile(path, 'debug.log', 'log\n');
		assert.deepEqual(statusOf(repository), {});
		assert.equal(repository.status({ ignored: true })[0].ignored, true);

		renameSync(join(path, 'old.txt'), join(path, 'new.txt'));
		repository.add(['old.txt', 'new.txt']);

		const [renamed] = repository.status({ renames: true });
		assert.deepEqual([renamed.path, renamed.oldPath, renamed.index], ['new.txt', 'old.txt', 'renamed']);
	});

	test('add stages deletions and respects force', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { '.gitignore': '*.log\n', 'a.txt': 'a\n' });

		rmSync(join(path, 'a.txt'));
		writeFile(path, 'debug.log', 'log\n');
		repository.add(['*']);

		assert.deepEqual(statusOf(repository), { 'a.txt': ['deleted', null] });

		repository.add(['debug.log'], { force: true });

		assert.throws(() => repository.add('a.txt'), {
			name: 'TypeError',
			message: 'paths must be an array, got string',
		});
		assert.deepEqual(statusOf(repository)['debug.log'], ['new', null]);
	});

	test('sees changes other processes make to the index', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });

		writeFile(path, 'b.txt', 'b\n');
		git(path, 'add', 'b.txt');

		const commit = repository.commit({ message: 'Staged elsewhere' });
		assert.deepEqual(
			repository.getTree(commit.tree).map(entry => entry.name),
			['a.txt', 'b.txt']
		);

		writeFile(path, 'c.txt', 'c\n');
		git(path, 'add', 'c.txt');
		repository.add(['a.txt']);
		assert.equal(git(path, 'diff', '--cached', '--name-only'), 'c.txt');
	});

	test('unstage', () => {
		const { path, repository } = createRepository();

		writeFile(path, 'first.txt', 'a\n');
		repository.add(['first.txt']);
		repository.unstage(['first.txt']);
		assert.deepEqual(statusOf(repository), { 'first.txt': [null, 'new'] });

		commitFiles(repository, { 'a.txt': 'a\n' });
		writeFile(path, 'a.txt', 'b\n');
		repository.add(['a.txt']);
		repository.unstage(['a.txt']);
		assert.deepEqual(statusOf(repository)['a.txt'], [null, 'modified']);
	});

	test('fails in bare repositories', () => {
		const { repository } = createRepository({ bare: true });
		assert.throws(() => repository.status(), { code: 'EBAREREPO' });
	});
});

suite('checkout and reset', () => {
	test('checks out branches and detaches at other revisions', () => {
		const { path, repository } = createRepository();
		const first = commitFiles(repository, { 'a.txt': 'first\n' });
		commitFiles(repository, { 'a.txt': 'second\n', 'b.txt': 'b\n' });

		repository.createBranch('old', first.id);
		repository.checkout('old');
		assert.equal(repository.head().name, 'refs/heads/old');
		assert.equal(readFileSync(join(path, 'a.txt'), 'utf8'), 'first\n');
		assert.equal(existsSync(join(path, 'b.txt')), false);

		repository.checkout('refs/heads/main');
		assert.equal(repository.head().name, 'refs/heads/main');

		repository.checkout('HEAD~1');
		assert.equal(repository.isHeadDetached, true);
		assert.equal(repository.revparse('HEAD'), first.id);
		assert.equal(git(path, 'status', '--porcelain'), '');
	});

	test('refuses to overwrite local changes unless forced', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'first\n' });
		repository.createBranch('old');
		commitFiles(repository, { 'a.txt': 'second\n' });

		writeFile(path, 'a.txt', 'local\n');
		assert.throws(() => repository.checkout('old'), { code: 'ECONFLICT', errorClass: 'checkout' });
		assert.equal(repository.head().name, 'refs/heads/main');

		repository.checkout('old', { force: true });
		assert.equal(readFileSync(join(path, 'a.txt'), 'utf8'), 'first\n');
	});

	test('reset modes', () => {
		const { path, repository } = createRepository();
		const first = commitFiles(repository, { 'a.txt': 'first\n' });
		commitFiles(repository, { 'a.txt': 'second\n' });

		repository.reset('HEAD~1', { mode: 'soft' });
		assert.equal(repository.revparse('main'), first.id);
		assert.deepEqual(statusOf(repository), { 'a.txt': ['modified', null] });

		repository.reset('HEAD');
		assert.deepEqual(statusOf(repository), { 'a.txt': [null, 'modified'] });

		repository.reset('HEAD', { mode: 'hard' });
		assert.deepEqual(statusOf(repository), {});
		assert.equal(readFileSync(join(path, 'a.txt'), 'utf8'), 'first\n');

		assert.throws(() => repository.reset('HEAD', { mode: 'keep' }), { name: 'TypeError' });
	});
});

suite('merge', () => {
	function divergedRepository(ours, theirs) {
		const created = createRepository();
		const { repository } = created;
		commitFiles(repository, { 'base.txt': 'base\n' }, 'Base');
		repository.createBranch('feature');
		commitFiles(repository, ours, 'Ours');
		repository.checkout('feature');
		commitFiles(repository, theirs, 'Theirs');
		repository.checkout('main');
		return created;
	}

	test('up to date and fast-forward', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });
		repository.createBranch('behind');
		const ahead = commitFiles(repository, { 'b.txt': 'b\n' });

		assert.deepEqual(repository.merge('behind'), { type: 'up-to-date', conflicts: [] });

		repository.checkout('behind');
		assert.deepEqual(repository.merge('main', { fastForward: 'never' }), { type: 'merge', conflicts: [] });
		assert.equal(repository.commit({ message: 'No fast-forward' }).parents.length, 2);

		repository.checkout('main');

		repository.reset('HEAD~1', { mode: 'hard' });
		assert.deepEqual(repository.merge(ahead.id), { type: 'fast-forward', conflicts: [] });
		assert.equal(repository.revparse('main'), ahead.id);
		assert.equal(readFileSync(join(path, 'b.txt'), 'utf8'), 'b\n');
	});

	test('merge commit', () => {
		const { path, repository } = divergedRepository({ 'ours.txt': 'ours\n' }, { 'theirs.txt': 'theirs\n' });
		const ours = repository.revparse('main');
		const theirs = repository.revparse('feature');

		assert.throws(() => repository.merge('feature', { fastForward: 'only' }), /Cannot fast-forward/);

		assert.deepEqual(repository.merge('feature'), { type: 'merge', conflicts: [] });
		assert.equal(repository.state, 'merge');

		const merge = repository.commit({ message: 'Merge feature' });
		assert.deepEqual(merge.parents, [ours, theirs]);
		assert.equal(repository.state, 'none');
		assert.equal(readFileSync(join(path, 'theirs.txt'), 'utf8'), 'theirs\n');
		git(path, 'fsck', '--strict');
	});

	test('conflicts', () => {
		const { path, repository } = divergedRepository({ 'base.txt': 'ours\n' }, { 'base.txt': 'theirs\n' });

		assert.deepEqual(repository.merge('feature'), { type: 'merge', conflicts: ['base.txt'] });
		assert.equal(repository.status()[0].conflicted, true);
		assert.match(readFileSync(join(path, 'base.txt'), 'utf8'), /<<<<<<< HEAD/);
		assert.throws(() => repository.commit({ message: 'Merge' }), {
			message: 'Cannot commit with unresolved conflicts',
		});

		writeFile(path, 'base.txt', 'resolved\n');
		repository.add(['base.txt']);

		const merge = repository.commit({ message: 'Merge' });
		assert.equal(merge.parents.length, 2);
		assert.equal(repository.readBlob('HEAD:base.txt').toString(), 'resolved\n');
	});
});
