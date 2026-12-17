import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { suite, test } from 'node:test';
import { Repository } from '../lib/index.js';
import { commitFiles, createRepository, git, temporaryDirectory } from './helpers.js';

suite('submodules', () => {
	async function superproject() {
		const library = createRepository();
		const libraryCommit = commitFiles(library.repository, { 'library.txt': 'library\n' }, 'Library');

		const parent = createRepository();
		commitFiles(parent.repository, { 'README.md': '# Parent\n' }, 'Parent');

		const added = await parent.repository.addSubmodule(library.path, 'vendor/library');
		parent.repository.commit({ message: 'Add library' });

		return { library, libraryCommit, parent, added };
	}

	test('add', async () => {
		const { library, libraryCommit, parent, added } = await superproject();

		assert.equal(added.name, 'vendor/library');
		assert.equal(added.path, 'vendor/library');
		assert.equal(added.url, library.path);
		assert.equal(added.indexId, libraryCommit.id);
		assert.equal(added.workdirId, libraryCommit.id);
		assert.ok(added.status.includes('index-added'));

		assert.match(readFileSync(join(parent.path, '.gitmodules'), 'utf8'), /path = vendor\/library/);
		assert.equal(readFileSync(join(parent.path, 'vendor/library/library.txt'), 'utf8'), 'library\n');
		assert.match(git(parent.path, 'submodule', 'status'), new RegExp(`^ ${libraryCommit.id} vendor/library`));
	});

	test('list, look up and open', async () => {
		const { libraryCommit, parent } = await superproject();

		const [submodule] = parent.repository.submodules();
		assert.equal(submodule.name, 'vendor/library');
		assert.equal(submodule.headId, libraryCommit.id);
		assert.deepEqual(submodule.status, ['in-head', 'in-index', 'in-config', 'in-workdir']);

		assert.deepEqual(parent.repository.getSubmodule('vendor/library'), submodule);
		assert.equal(parent.repository.getSubmodule('missing'), null);

		const opened = parent.repository.openSubmodule('vendor/library');
		assert.equal(opened.revparse('HEAD'), libraryCommit.id);
		assert.equal(opened.readBlob('HEAD:library.txt').toString(), 'library\n');
	});

	test('a clone initializes and updates submodules on request', async () => {
		const { libraryCommit, parent } = await superproject();
		const clone = await Repository.clone(parent.path, join(temporaryDirectory(), 'clone'));

		assert.ok(clone.getSubmodule('vendor/library').status.includes('workdir-uninitialized'));
		await assert.rejects(clone.updateSubmodule('vendor/library'));

		await clone.updateSubmodule('vendor/library', { init: true });

		const updated = clone.getSubmodule('vendor/library');
		assert.equal(updated.workdirId, libraryCommit.id);
		assert.equal(updated.status.includes('workdir-uninitialized'), false);
		assert.ok(existsSync(join(clone.workdir, 'vendor/library/library.txt')));

		clone.initSubmodule('vendor/library', { overwrite: true });
		clone.syncSubmodule('vendor/library');
		assert.equal(clone.getConfig('submodule.vendor/library.url'), updated.url);
	});

	test('update checks out the recorded commit after the parent moves it', async () => {
		const { library, parent } = await superproject();
		const update = commitFiles(library.repository, { 'library.txt': 'updated\n' }, 'Update');

		const submodule = parent.repository.openSubmodule('vendor/library');
		await submodule.fetch();
		submodule.checkout(update.id);
		parent.repository.add(['vendor/library']);
		parent.repository.commit({ message: 'Update library' });

		const clone = await Repository.clone(parent.path, join(temporaryDirectory(), 'clone'));
		await clone.updateSubmodule('vendor/library', { init: true });

		assert.equal(clone.openSubmodule('vendor/library').revparse('HEAD'), update.id);
	});

	test('rejects invalid arguments', async () => {
		const { parent } = await superproject();

		await assert.rejects(parent.repository.addSubmodule(5, 'path'), { name: 'TypeError' });
		await assert.rejects(parent.repository.updateSubmodule('missing'), { code: 'ENOTFOUND' });
		assert.throws(() => parent.repository.openSubmodule('missing'), { code: 'ENOTFOUND' });
	});
});
