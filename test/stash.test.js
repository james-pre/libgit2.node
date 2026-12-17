import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { suite, test } from 'node:test';
import { author, commitFiles, createRepository, git, writeFile } from './helpers.js';

suite('stash', () => {
	test('returns null when there is nothing to stash', () => {
		const { repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });

		assert.equal(repository.stash(), null);
		assert.deepEqual(repository.stashes(), []);
	});

	test('saves, lists, applies, pops and drops', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });

		writeFile(path, 'a.txt', 'changed\n');
		const id = repository.stash({ message: 'Work in progress', stasher: author });

		assert.match(id, /^[0-9a-f]{40}$/);
		assert.equal(readFileSync(join(path, 'a.txt'), 'utf8'), 'a\n');
		assert.deepEqual(repository.stashes(), [{ index: 0, message: 'On main: Work in progress', id }]);
		assert.equal(git(path, 'stash', 'list', '--format=%H %gs'), `${id} On main: Work in progress`);

		repository.applyStash();
		assert.equal(readFileSync(join(path, 'a.txt'), 'utf8'), 'changed\n');
		assert.equal(repository.stashes().length, 1);

		repository.reset('HEAD', { mode: 'hard' });
		repository.popStash(0);
		assert.equal(readFileSync(join(path, 'a.txt'), 'utf8'), 'changed\n');
		assert.deepEqual(repository.stashes(), []);

		repository.stash({ message: 'First' });
		writeFile(path, 'a.txt', 'again\n');
		repository.stash({ message: 'Second' });

		assert.deepEqual(
			repository.stashes().map(entry => entry.message),
			['On main: Second', 'On main: First']
		);

		repository.dropStash(1);
		assert.deepEqual(
			repository.stashes().map(entry => entry.message),
			['On main: Second']
		);
		assert.throws(() => repository.dropStash(5), { code: 'ENOTFOUND' });
		assert.throws(() => repository.dropStash(-1), { name: 'TypeError' });
	});

	test('untracked files, kept index and reinstated index', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n', 'b.txt': 'b\n' });

		writeFile(path, 'untracked.txt', 'untracked\n');
		assert.equal(repository.stash(), null);

		repository.stash({ includeUntracked: true });
		assert.equal(existsSync(join(path, 'untracked.txt')), false);
		repository.popStash();
		assert.equal(existsSync(join(path, 'untracked.txt')), true);

		writeFile(path, 'a.txt', 'staged\n');
		repository.add(['a.txt']);
		writeFile(path, 'b.txt', 'unstaged\n');

		repository.stash({ keepIndex: true });
		assert.deepEqual(
			repository.status({ untracked: false }).map(entry => [entry.path, entry.index, entry.workdir]),
			[['a.txt', 'modified', null]]
		);

		repository.reset('HEAD', { mode: 'hard' });
		repository.popStash(0, { reinstateIndex: true });
		assert.deepEqual(
			repository.status({ untracked: false }).map(entry => [entry.path, entry.index, entry.workdir]),
			[
				['a.txt', 'modified', null],
				['b.txt', null, 'modified'],
			]
		);
	});

	test('refuses to apply over conflicting changes', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });

		writeFile(path, 'a.txt', 'stashed\n');
		repository.stash();
		writeFile(path, 'a.txt', 'local\n');

		assert.throws(() => repository.applyStash());
		assert.equal(readFileSync(join(path, 'a.txt'), 'utf8'), 'local\n');
		assert.equal(repository.stashes().length, 1);
	});

	test('applies stash commits that are not in the stash list', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });

		writeFile(path, 'a.txt', 'kept\n');
		const kept = repository.stash({ message: 'Kept' });

		writeFile(path, 'a.txt', 'changed\n');
		writeFile(path, 'new.txt', 'untracked\n');
		git(path, 'stash', 'push', '--include-untracked', '--message', 'Elsewhere');
		const elsewhere = git(path, 'rev-parse', 'stash@{0}');
		git(path, 'stash', 'drop');

		assert.equal(existsSync(join(path, 'new.txt')), false);

		repository.applyStash(elsewhere);
		assert.equal(readFileSync(join(path, 'a.txt'), 'utf8'), 'changed\n');
		assert.equal(readFileSync(join(path, 'new.txt'), 'utf8'), 'untracked\n');
		assert.deepEqual(
			repository.stashes().map(entry => entry.id),
			[kept]
		);
		assert.equal(git(path, 'stash', 'list', '--format=%H'), kept);
	});

	test('applying a stash commit leaves no stash behind when it fails', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });

		writeFile(path, 'a.txt', 'stashed\n');
		const id = repository.stash();
		repository.dropStash();
		writeFile(path, 'a.txt', 'local\n');

		assert.throws(() => repository.applyStash(id), { code: 'ECONFLICT' });
		assert.equal(readFileSync(join(path, 'a.txt'), 'utf8'), 'local\n');
		assert.equal(repository.getReference('refs/stash'), null);

		assert.throws(() => repository.applyStash('HEAD'), { message: "'HEAD' is not a stash commit" });
		assert.throws(() => repository.applyStash(true), { name: 'TypeError' });
		assert.equal(repository.getReference('refs/stash'), null);
	});
});
