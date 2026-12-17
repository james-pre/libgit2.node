import assert from 'node:assert/strict';
import { existsSync, readFileSync, realpathSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { suite, test } from 'node:test';
import { Repository } from '../lib/index.js';
import { commitFiles, createRepository, git, temporaryDirectory } from './helpers.js';

suite('worktrees', () => {
	test('add, list, open and look up', () => {
		const { path, repository } = createRepository();
		const commit = commitFiles(repository, { 'a.txt': 'a\n' });
		const worktreePath = join(temporaryDirectory(), 'feature');

		const added = repository.addWorktree('feature', worktreePath);
		assert.deepEqual(added, { name: 'feature', path: worktreePath, locked: false, lockReason: null, valid: true });

		assert.equal(repository.getReference('feature').id, commit.id);
		assert.equal(readFileSync(join(worktreePath, 'a.txt'), 'utf8'), 'a\n');
		assert.deepEqual(repository.worktrees(), [added]);
		assert.deepEqual(repository.getWorktree('feature'), added);
		assert.equal(repository.getWorktree('missing'), null);
		assert.match(
			git(path, 'worktree', 'list', '--porcelain'),
			new RegExp(`worktree ${realpathSync(worktreePath)}`)
		);

		const opened = repository.openWorktree('feature');
		assert.equal(opened.isWorktree, true);
		assert.equal(repository.isWorktree, false);
		assert.equal(opened.head().name, 'refs/heads/feature');
		assert.equal(new Repository(worktreePath).isWorktree, true);
	});

	test('checks out an existing branch', () => {
		const { repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });
		repository.createBranch('existing');

		repository.addWorktree('other', join(temporaryDirectory(), 'other'), { branch: 'existing' });
		assert.equal(repository.openWorktree('other').head().name, 'refs/heads/existing');
		assert.throws(
			() => repository.addWorktree('again', join(temporaryDirectory(), 'again'), { branch: 'missing' }),
			{
				code: 'ENOTFOUND',
			}
		);
	});

	test('lock and unlock', () => {
		const { repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });
		repository.addWorktree('feature', join(temporaryDirectory(), 'feature'), { lock: true });

		assert.equal(repository.getWorktree('feature').locked, true);
		assert.equal(repository.unlockWorktree('feature'), true);
		assert.equal(repository.unlockWorktree('feature'), false);

		repository.lockWorktree('feature', 'On a removable drive');
		assert.deepEqual(
			[repository.getWorktree('feature').locked, repository.getWorktree('feature').lockReason],
			[true, 'On a removable drive']
		);
	});

	test('prune', () => {
		const { repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });
		const removed = join(temporaryDirectory(), 'removed');
		const kept = join(temporaryDirectory(), 'kept');
		repository.addWorktree('removed', removed);
		repository.addWorktree('kept', kept);

		assert.throws(() => repository.pruneWorktree('removed'));

		rmSync(removed, { recursive: true });
		assert.equal(repository.getWorktree('removed').valid, false);
		repository.pruneWorktree('removed');
		assert.equal(repository.getWorktree('removed'), null);

		repository.pruneWorktree('kept', { valid: true, workingTree: true });
		assert.equal(existsSync(kept), false);
		assert.deepEqual(repository.worktrees(), []);
	});

	test('remote operations work from a worktree', async () => {
		const { repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });
		const bare = Repository.init(join(temporaryDirectory(), 'bare.git'), { bare: true });
		repository.createRemote('origin', bare.path);

		repository.addWorktree('feature', join(temporaryDirectory(), 'feature'));
		const worktree = repository.openWorktree('feature');
		await worktree.push('origin', ['refs/heads/feature:refs/heads/feature']);
		await worktree.fetch();

		assert.equal(worktree.revparse('origin/feature'), repository.revparse('feature'));
	});
});
