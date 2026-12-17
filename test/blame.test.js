import assert from 'node:assert/strict';
import { suite, test } from 'node:test';
import { author, createRepository, writeFile } from './helpers.js';

suite('blame', () => {
	function history() {
		const created = createRepository();
		const { path, repository } = created;
		const other = {
			name: 'Other Author',
			email: 'other@example.com',
			time: new Date('2026-02-03T00:00:00Z'),
			offset: 0,
		};

		writeFile(path, 'file.txt', 'one\ntwo\nthree\n');
		repository.add(['file.txt']);
		const first = repository.commit({ message: 'First', author });

		writeFile(path, 'file.txt', 'one\n2\nthree\nfour\n');
		repository.add(['file.txt']);
		const second = repository.commit({ message: 'Second', author: other });

		return { ...created, first, second, other };
	}

	test('attributes each line to the commit that last changed it', async () => {
		const { repository, first, second, other } = history();

		const hunks = await repository.blame('file.txt');

		assert.deepEqual(
			hunks.map(hunk => [hunk.startLine, hunk.lines, hunk.commit]),
			[
				[1, 1, first.id],
				[2, 1, second.id],
				[3, 1, first.id],
				[4, 1, second.id],
			]
		);
		assert.deepEqual(hunks[0].author, author);
		assert.deepEqual(hunks[1].author, other);
		assert.equal(hunks[1].committer.name, 'Test User');
		assert.deepEqual(
			[hunks[2].originalCommit, hunks[2].originalPath, hunks[2].originalStartLine],
			[first.id, 'file.txt', 3]
		);
		assert.equal(hunks[0].boundary, true);
		assert.equal(hunks[1].boundary, false);
	});

	test('options', async () => {
		const { repository, first, second } = history();

		assert.deepEqual(
			(await repository.blame('file.txt', { from: 'HEAD~1' })).map(hunk => [
				hunk.startLine,
				hunk.lines,
				hunk.commit,
			]),
			[[1, 3, first.id]]
		);
		assert.deepEqual(
			(await repository.blame('file.txt', { startLine: 2, endLine: 3 })).map(hunk => [
				hunk.startLine,
				hunk.commit,
			]),
			[
				[2, second.id],
				[3, first.id],
			]
		);

		const bounded = await repository.blame('file.txt', { to: 'HEAD' });
		assert.ok(bounded.every(hunk => hunk.commit == second.id && hunk.boundary));
	});

	test('rejects missing files and invalid options', async () => {
		const { repository } = history();

		await assert.rejects(repository.blame('missing.txt'), { code: 'ENOTFOUND' });
		await assert.rejects(repository.blame('file.txt', { from: 'missing' }), { code: 'ENOTFOUND' });
		await assert.rejects(repository.blame('file.txt', { startLine: 0 }), { name: 'TypeError' });
		await assert.rejects(repository.blame(5), { name: 'TypeError', message: 'path must be a string, got number' });
	});
});
