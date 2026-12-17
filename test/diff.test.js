import assert from 'node:assert/strict';
import { suite, test } from 'node:test';
import { commitFiles, createRepository, git, writeFile } from './helpers.js';

suite('diff', () => {
	function repositoryWithHistory() {
		const created = createRepository();
		const { repository } = created;
		commitFiles(repository, { 'a.txt': 'one\ntwo\nthree\n', 'b.txt': 'b\n' }, 'First');
		commitFiles(repository, { 'a.txt': 'one\n2\nthree\nfour\n', 'c.txt': 'c\n' }, 'Second');
		return created;
	}

	test('between revisions matches git', () => {
		const { path, repository } = repositoryWithHistory();
		const diff = repository.diff({ from: 'HEAD~1', to: 'HEAD' });

		assert.deepEqual(
			diff.files.map(file => [file.status, file.newPath, file.insertions, file.deletions]),
			[
				['modified', 'a.txt', 2, 1],
				['added', 'c.txt', 1, 0],
			]
		);
		assert.equal(diff.insertions, 3);
		assert.equal(diff.deletions, 1);
		assert.equal(diff.files[1].oldId, '0'.repeat(40));
		assert.equal(diff.files[1].newId, git(path, 'rev-parse', 'HEAD:c.txt'));
		assert.equal(diff.patch, git(path, 'diff', 'HEAD~1', 'HEAD') + '\n');
	});

	test('working directory, index and cached', () => {
		const { path, repository } = repositoryWithHistory();
		writeFile(path, 'a.txt', 'changed\n');
		writeFile(path, 'b.txt', 'staged\n');
		repository.add(['b.txt']);
		writeFile(path, 'd.txt', 'untracked\n');

		assert.deepEqual(
			repository.diff().files.map(file => file.newPath),
			['a.txt']
		);
		assert.deepEqual(
			repository.diff({ cached: true }).files.map(file => file.newPath),
			['b.txt']
		);
		assert.deepEqual(
			repository.diff({ from: 'HEAD' }).files.map(file => file.newPath),
			['a.txt', 'b.txt']
		);
		assert.deepEqual(
			repository.diff({ untracked: true }).files.map(file => [file.newPath, file.status]),
			[
				['a.txt', 'modified'],
				['d.txt', 'untracked'],
			]
		);
		assert.deepEqual(
			repository.diff({ from: 'HEAD', paths: ['b.txt'] }).files.map(file => file.newPath),
			['b.txt']
		);
	});

	test('cached diff on an unborn branch', () => {
		const { path, repository } = createRepository();
		writeFile(path, 'a.txt', 'a\n');
		repository.add(['a.txt']);

		assert.deepEqual(
			repository.diff({ cached: true }).files.map(file => [file.status, file.newPath]),
			[['added', 'a.txt']]
		);
	});

	test('options', () => {
		const { path, repository } = repositoryWithHistory();

		assert.equal(repository.diff({ from: 'HEAD~1', to: 'HEAD', patch: false }).patch, null);
		assert.equal(
			repository.diff({ from: 'HEAD~1', to: 'HEAD', contextLines: 0 }).patch,
			git(path, 'diff', '-U0', 'HEAD~1', 'HEAD') + '\n'
		);

		git(path, 'mv', 'b.txt', 'renamed.txt');
		git(path, '-c', 'user.name=Test', '-c', 'user.email=test@example.com', 'commit', '-qm', 'Rename');

		const [renamed] = repository.diff({ from: 'HEAD~1', to: 'HEAD', renames: true }).files;
		assert.deepEqual([renamed.status, renamed.oldPath, renamed.newPath], ['renamed', 'b.txt', 'renamed.txt']);

		assert.throws(() => repository.diff({ to: 'HEAD' }), { name: 'TypeError' });
		assert.throws(() => repository.diff({ from: 'HEAD', to: 'HEAD', cached: true }), { name: 'TypeError' });
	});

	test('binary files', () => {
		const { repository } = createRepository();
		commitFiles(repository, { 'image.bin': Buffer.from([0, 1, 2, 3]) });
		commitFiles(repository, { 'image.bin': Buffer.from([0, 4, 5, 6]) });

		const [file] = repository.diff({ from: 'HEAD~1', to: 'HEAD' }).files;
		assert.equal(file.binary, true);
		assert.equal(file.insertions, 0);
	});
});
