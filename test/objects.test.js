import assert from 'node:assert/strict';
import { suite, test } from 'node:test';
import { author, commitFiles, createRepository, git, writeFile } from './helpers.js';

suite('commit', () => {
	test('creates a root commit on the unborn branch', () => {
		const { path, repository } = createRepository();
		writeFile(path, 'README.md', '# Test\n');
		repository.add(['README.md']);

		const commit = repository.commit({ message: '\n\nInitial commit\n\nWith a body.  \n\n', author });

		assert.deepEqual(commit.parents, []);
		assert.equal(commit.message, 'Initial commit\n\nWith a body.\n');
		assert.equal(commit.summary, 'Initial commit');
		assert.equal(commit.body, 'With a body.');
		assert.deepEqual(commit.author, { ...author, offset: 60 });
		assert.equal(commit.committer.name, 'Test User');
		assert.equal(repository.head().name, 'refs/heads/main');
		assert.equal(repository.isHeadUnborn, false);

		git(path, 'fsck', '--strict');
		assert.equal(
			git(path, 'log', '--format=%H %an <%ae> %at %ai %s'),
			`${commit.id} Test Author <author@example.com> 1767323045 2026-01-02 04:04:05 +0100 Initial commit`
		);
	});

	test('chains commits and reports parents', () => {
		const { path, repository } = createRepository();
		const first = commitFiles(repository, { 'a.txt': 'a\n' }, 'First');
		const second = commitFiles(repository, { 'b.txt': 'b\n' }, 'Second');

		assert.deepEqual(second.parents, [first.id]);
		assert.equal(git(path, 'rev-parse', 'HEAD~1'), first.id);
		assert.equal(second.body, null);
	});

	test('refuses empty commits unless allowed', () => {
		const { repository } = createRepository();

		assert.throws(() => repository.commit({ message: 'Empty' }), { message: 'Nothing to commit' });

		const first = commitFiles(repository, { 'a.txt': 'a\n' });
		assert.throws(() => repository.commit({ message: 'Again' }), { message: 'Nothing to commit' });

		const empty = repository.commit({ message: 'Empty', allowEmpty: true });
		assert.equal(empty.tree, first.tree);
	});

	test('rejects empty messages', () => {
		const { repository } = createRepository();
		writeFile(repository.workdir, 'a.txt', 'a\n');
		repository.add(['a.txt']);

		assert.throws(() => repository.commit({ message: ' \n\n' }), { message: 'Message is empty' });
	});

	test('updateRef', () => {
		const { path, repository } = createRepository();
		const first = commitFiles(repository, { 'a.txt': 'a\n' });

		writeFile(path, 'b.txt', 'b\n');
		repository.add(['b.txt']);

		const detached = repository.commit({ message: 'Not on a branch', updateRef: null });
		assert.deepEqual(detached.parents, [first.id]);
		assert.equal(repository.revparse('HEAD'), first.id);

		repository.createBranch('other');
		const other = repository.commit({ message: 'On other', updateRef: 'refs/heads/other' });
		assert.deepEqual(other.parents, [first.id]);
		assert.equal(repository.revparse('other'), other.id);
		assert.equal(repository.revparse('main'), first.id);
	});

	test('requires a signature when none is configured', () => {
		const { repository } = createRepository();
		repository.deleteConfig('user.name');
		repository.deleteConfig('user.email');

		writeFile(repository.workdir, 'a.txt', 'a\n');
		repository.add(['a.txt']);

		if (repository.defaultSignature() === null) {
			assert.throws(() => repository.commit({ message: 'No author' }), /No signature given/);
		}

		const commit = repository.commit({ message: 'With author', author });
		assert.equal(commit.committer.email, repository.defaultSignature()?.email ?? author.email);
	});

	test('validates signatures', () => {
		const { repository } = createRepository();
		writeFile(repository.workdir, 'a.txt', 'a\n');
		repository.add(['a.txt']);

		assert.throws(() => repository.commit({ message: 'x', author: { name: 'A' } }), {
			name: 'TypeError',
			message: 'CommitOptions.author.email is required',
		});
		assert.throws(() => repository.commit({ message: 'x', author: { ...author, time: 'soon' } }), {
			name: 'TypeError',
			message: 'CommitOptions.author.time must be a date or a number, got string',
		});
		assert.throws(() => repository.commit({ message: 'x', author: { ...author, time: new Date('soon') } }), {
			name: 'TypeError',
			message: 'CommitOptions.author.time must be a valid date',
		});
		assert.throws(() => repository.commit({ message: 'x', author: { ...author, offset: 1.5 } }), {
			name: 'TypeError',
		});

		const commit = repository.commit({ message: 'x', author: { ...author, time: author.time.getTime() + 999 } });
		assert.deepEqual(commit.author, author);
	});
});

suite('objects', () => {
	test('revparse and getCommit', () => {
		const { repository } = createRepository();
		const first = commitFiles(repository, { 'a.txt': 'a\n' }, 'First');
		const second = commitFiles(repository, { 'a.txt': 'b\n' }, 'Second');

		assert.equal(repository.revparse('HEAD'), second.id);
		assert.equal(repository.revparse('HEAD~1'), first.id);
		assert.equal(repository.revparse('HEAD^{tree}'), second.tree);
		assert.deepEqual(repository.getCommit('main~1'), first);
		assert.throws(() => repository.revparse('missing'), { code: 'ENOTFOUND' });
		assert.throws(() => repository.getCommit('HEAD:a.txt'), { code: 'EINVALIDSPEC' });
	});

	test('getTree and readBlob', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { 'README.md': '# Test\n', 'src/index.js': 'export {};\n' });

		const root = repository.getTree('HEAD^{tree}');
		assert.deepEqual(
			root.map(entry => [entry.name, entry.type, entry.mode]),
			[
				['README.md', 'blob', 0o100644],
				['src', 'tree', 0o40000],
			]
		);
		assert.equal(root[0].id, git(path, 'rev-parse', 'HEAD:README.md'));

		assert.deepEqual(
			repository.getTree('HEAD:src').map(entry => entry.name),
			['index.js']
		);

		const blob = repository.readBlob('HEAD:src/index.js');
		assert.ok(Buffer.isBuffer(blob));
		assert.equal(blob.toString(), 'export {};\n');
		assert.throws(() => repository.readBlob('HEAD:src'), { code: 'EINVALIDSPEC' });
	});

	test('log', () => {
		const { repository } = createRepository();
		const commits = [];
		for (let i = 0; i < 4; i++) commits.push(commitFiles(repository, { 'a.txt': `${i}\n` }, `Commit ${i}`));

		repository.createBranch('side', commits[1].id);
		repository.checkout('side');
		const side = commitFiles(repository, { 'b.txt': 'side\n' }, 'Side');
		repository.checkout('main');

		const ids = log => log.map(commit => commit.id);

		assert.deepEqual(ids(repository.log({ order: 'topological' })), commits.map(commit => commit.id).reverse());
		assert.deepEqual(ids(repository.log({ limit: 2, order: 'topological' })), [commits[3].id, commits[2].id]);
		assert.deepEqual(ids(repository.log({ reverse: true, order: 'topological' })), ids(commits));
		assert.deepEqual(ids(repository.log({ from: ['side'], hide: ['main'] })), [side.id]);
		assert.equal(repository.log({ from: ['main', 'side'] }).length, 5);
		assert.throws(() => repository.log({ order: 'random' }), {
			name: 'TypeError',
			message: "LogOptions.order must be one of 'none', 'time', 'topological', got 'random'",
		});
		assert.throws(() => repository.log({ limit: -1 }), {
			message: 'LogOptions.limit must be an integer between 0 and 2147483647, got -1',
		});
		assert.throws(() => repository.log({ order: 1 }), { message: 'LogOptions.order must be a string, got number' });
	});

	test('log of an unborn branch is empty', () => {
		const { repository } = createRepository();
		assert.deepEqual(repository.log(), []);
	});

	test('isAncestor', () => {
		const { repository } = createRepository();
		const first = commitFiles(repository, { 'a.txt': 'a\n' }, 'First').id;
		repository.createBranch('side');
		const second = commitFiles(repository, { 'b.txt': 'b\n' }, 'Second').id;
		repository.checkout('side');
		const side = commitFiles(repository, { 'c.txt': 'c\n' }, 'Side').id;

		assert.equal(repository.isAncestor(first, second), true);
		assert.equal(repository.isAncestor(second, first), false);
		assert.equal(repository.isAncestor(first, first), true);
		assert.equal(repository.isAncestor('main', side), false);
		assert.equal(repository.isAncestor('main~1', 'side'), true);
		assert.throws(() => repository.isAncestor('missing', 'main'), { code: 'ENOTFOUND' });
	});
});
