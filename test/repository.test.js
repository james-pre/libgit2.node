import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdirSync, realpathSync } from 'node:fs';
import { join } from 'node:path';
import { suite, test } from 'node:test';
import { Repository, features, version } from '../lib/index.js';
import { commitFiles, createRepository, temporaryDirectory } from './helpers.js';

suite('library', () => {
	test('version', () => {
		assert.match(version(), /^\d+\.\d+\.\d+/);
	});

	test('features', () => {
		assert.ok(features().includes('threads'));
	});
});

suite('Repository', () => {
	test('init creates a repository with an unborn HEAD', () => {
		const { path, repository } = createRepository();

		assert.equal(repository.path, join(realpathSync(path), '.git') + '/');
		assert.equal(repository.workdir, realpathSync(path) + '/');
		assert.equal(repository.isBare, false);
		assert.equal(repository.isHeadUnborn, true);
		assert.equal(repository.isHeadDetached, false);
		assert.equal(repository.state, 'none');
		assert.equal(repository.head(), null);
	});

	test('isEmpty', () => {
		const repository = Repository.init(temporaryDirectory());
		assert.equal(repository.isEmpty, true);
		assert.equal(Repository.init(temporaryDirectory(), { initialHead: 'not-the-default' }).isEmpty, false);

		repository.setConfig('user.name', 'Test User');
		repository.setConfig('user.email', 'user@example.com');
		commitFiles(repository, { 'a.txt': 'a\n' });
		assert.equal(repository.isEmpty, false);
	});

	test('init creates missing directories and bare repositories', () => {
		const path = join(temporaryDirectory(), 'nested', 'bare.git');
		const repository = Repository.init(path, { bare: true });

		assert.equal(repository.isBare, true);
		assert.equal(repository.workdir, null);
	});

	test('open', () => {
		const { path, repository } = createRepository();
		commitFiles(repository, { 'file.txt': 'content\n' });

		const opened = new Repository(path);
		assert.equal(opened.path, repository.path);
		assert.equal(opened.isEmpty, false);
	});

	test('open only searches parent directories with search', () => {
		const { path } = createRepository();
		const nested = join(path, 'a', 'b');
		mkdirSync(nested, { recursive: true });

		assert.throws(() => new Repository(nested), { code: 'ENOTFOUND', errorClass: 'repository' });
		assert.equal(new Repository(nested, { search: true }).workdir, realpathSync(path) + '/');
	});

	test('discover', () => {
		const { path, repository } = createRepository();
		const nested = join(path, 'a');
		mkdirSync(nested);

		assert.equal(Repository.discover(nested), repository.path);
		assert.equal(Repository.discover(temporaryDirectory()), null);
	});

	test('close', () => {
		const { repository } = createRepository();
		repository.close();

		assert.throws(() => repository.head(), { message: 'Repository is closed' });
		assert.throws(() => repository.isBare, { message: 'Repository is closed' });
		repository.close();
	});

	test('dispose closes the repository', () => {
		const { path } = createRepository();
		let disposed;

		{
			using repository = new Repository(path);
			disposed = repository;
		}

		assert.throws(() => disposed.head(), { message: 'Repository is closed' });
	});

	test('rejects invalid arguments', () => {
		assert.throws(() => Repository.init(5), { name: 'TypeError', message: 'path must be a string, got number' });
		assert.throws(() => new Repository('.', { bogus: true }), {
			name: 'TypeError',
			message: 'OpenOptions.bogus is not a recognized field',
		});
		assert.throws(() => new Repository('.', { search: 'yes' }), {
			name: 'TypeError',
			message: 'OpenOptions.search must be a boolean, got string',
		});
	});

	test('config', () => {
		const { repository } = createRepository();

		assert.equal(repository.getConfig('test.missing'), null);

		repository.setConfig('test.string', 'value');
		repository.setConfig('test.number', 42);
		repository.setConfig('test.flag', true);

		assert.equal(repository.getConfig('test.string'), 'value');
		assert.equal(repository.getConfig('test.number'), '42');
		assert.equal(repository.getConfig('test.flag'), 'true');

		assert.equal(repository.deleteConfig('test.string'), true);
		assert.equal(repository.deleteConfig('test.string'), false);
		assert.equal(repository.getConfig('test.string'), null);

		assert.throws(() => repository.setConfig('test.number', 1.5), { name: 'TypeError' });
	});

	test('defaultSignature', () => {
		const { repository } = createRepository();
		const signature = repository.defaultSignature();

		assert.equal(signature.name, 'Test User');
		assert.equal(signature.email, 'user@example.com');
		assert.ok(signature.time instanceof Date);
	});

	test('repositories left open are freed safely at exit, including in workers', () => {
		const { path } = createRepository();
		const script = `
			import { Worker } from 'node:worker_threads';
			import { Repository } from ${JSON.stringify(new URL('../lib/index.js', import.meta.url).href)};
			globalThis.kept = [new Repository(${JSON.stringify(path)}), new Repository(${JSON.stringify(path)})];
			const worker = new Worker(\`
				import(${JSON.stringify(new URL('../lib/index.js', import.meta.url).href)}).then(({ Repository }) => {
					globalThis.kept = new Repository(${JSON.stringify(path)});
				});
			\`, { eval: true });
			worker.on('exit', code => { if (code) process.exit(code); });
		`;

		execFileSync(process.execPath, ['--input-type=module', '-e', script], { stdio: 'pipe' });
	});
});
