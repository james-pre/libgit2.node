import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { chmodSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { after, before, suite, test } from 'node:test';
import { Repository } from '../lib/index.js';
import { commitFiles, createRepository, git, temporaryDirectory } from './helpers.js';

/**
 * Serves the repositories in `root` over smart HTTP from a separate process, since every call here blocks the event loop
 */
async function serve(root, credentials = '') {
	const server = spawn(
		process.execPath,
		[new URL('./fixtures/http-server.js', import.meta.url).pathname, root, credentials],
		{ stdio: ['ignore', 'pipe', 'inherit'] }
	);

	const port = await new Promise((resolve, reject) => {
		server.stdout.once('data', data => resolve(parseInt(data)));
		server.once('exit', code => reject(new Error(`The git HTTP server exited with ${code}`)));
	});

	return { url: `http://127.0.0.1:${port}`, close: () => server.kill() };
}

suite('remote configuration', () => {
	test('create, list, update and delete', () => {
		const { repository } = createRepository();

		assert.deepEqual(repository.remotes(), []);
		assert.equal(repository.getRemote('origin'), null);

		const origin = repository.createRemote('origin', 'https://example.com/a.git');
		assert.deepEqual(origin, {
			name: 'origin',
			url: 'https://example.com/a.git',
			pushUrl: null,
			fetchRefspecs: ['+refs/heads/*:refs/remotes/origin/*'],
			pushRefspecs: [],
		});

		repository.setRemoteUrl('origin', 'https://example.com/b.git');
		repository.setRemoteUrl('origin', 'ssh://example.com/b.git', { push: true });
		assert.deepEqual(
			[repository.getRemote('origin').url, repository.getRemote('origin').pushUrl],
			['https://example.com/b.git', 'ssh://example.com/b.git']
		);

		assert.throws(() => repository.createRemote('origin', 'https://example.com/c.git'), { code: 'EEXISTS' });
		assert.deepEqual(
			repository.remotes().map(remote => remote.name),
			['origin']
		);

		repository.deleteRemote('origin');
		assert.deepEqual(repository.remotes(), []);
	});
});

suite('local clone, fetch and push', () => {
	function upstreamRepository() {
		const created = createRepository();
		commitFiles(created.repository, { 'README.md': '# Upstream\n' }, 'Initial');
		created.repository.createBranch('develop');
		return created;
	}

	test('clone', () => {
		const upstream = upstreamRepository();
		const clone = Repository.clone(upstream.path, join(temporaryDirectory(), 'clone'));

		assert.equal(clone.revparse('HEAD'), upstream.repository.revparse('HEAD'));
		assert.equal(clone.head().name, 'refs/heads/main');
		assert.equal(clone.branches()[0].upstream, 'origin/main');
		assert.deepEqual(
			clone.branches({ type: 'remote' }).map(branch => branch.shorthand),
			['origin/HEAD', 'origin/develop', 'origin/main']
		);
		assert.equal(clone.readBlob('HEAD:README.md').toString(), '# Upstream\n');

		const bare = Repository.clone(upstream.path, join(temporaryDirectory(), 'bare'), {
			bare: true,
			branch: 'develop',
		});
		assert.equal(bare.isBare, true);
		assert.equal(bare.head().name, 'refs/heads/develop');
	});

	test('fetch', () => {
		const upstream = upstreamRepository();
		const clone = Repository.clone(upstream.path, join(temporaryDirectory(), 'clone'));

		const update = commitFiles(upstream.repository, { 'new.txt': 'new\n' }, 'Update');
		upstream.repository.createTag('v1');
		upstream.repository.deleteBranch('develop');

		clone.fetch('origin', { prune: true, tags: 'all' });

		assert.equal(clone.revparse('origin/main'), update.id);
		assert.equal(clone.revparse('main'), upstream.repository.revparse('HEAD~1'));
		assert.equal(clone.getReference('refs/remotes/origin/develop'), null);
		assert.deepEqual(
			clone.tags().map(tag => tag.name),
			['v1']
		);

		assert.deepEqual(clone.merge('origin/main'), { type: 'fast-forward', conflicts: [] });
		assert.equal(clone.revparse('HEAD'), update.id);

		assert.throws(() => clone.fetch('missing'), { code: 'ENOTFOUND' });
		assert.throws(() => clone.fetch('origin', { tags: 'some' }), { name: 'TypeError' });
	});

	test('push', () => {
		const upstream = upstreamRepository();
		const bare = Repository.init(join(temporaryDirectory(), 'bare.git'), { bare: true });
		upstream.repository.createRemote('origin', bare.path);

		upstream.repository.push('origin', [
			'refs/heads/main:refs/heads/main',
			'refs/heads/develop:refs/heads/develop',
		]);

		assert.equal(git(bare.path, 'rev-parse', 'main'), upstream.repository.revparse('main'));
		assert.equal(git(bare.path, 'rev-parse', 'develop'), upstream.repository.revparse('develop'));
	});

	test('push refuses to overwrite commits that are not present locally', () => {
		const upstream = upstreamRepository();
		const bare = Repository.init(join(temporaryDirectory(), 'bare.git'), { bare: true, initialHead: 'main' });
		upstream.repository.createRemote('origin', bare.path);
		upstream.repository.push('origin', ['refs/heads/main:refs/heads/main']);

		const other = Repository.clone(bare.path, join(temporaryDirectory(), 'other'));
		other.setConfig('user.name', 'Other');
		other.setConfig('user.email', 'other@example.com');
		commitFiles(other, { 'other.txt': 'other\n' }, 'Other');
		other.push('origin', ['refs/heads/main:refs/heads/main']);

		commitFiles(upstream.repository, { 'diverged.txt': 'diverged\n' }, 'Diverged');

		assert.throws(() => upstream.repository.push('origin', ['refs/heads/main:refs/heads/main']), {
			message: /not present locally/,
		});
		assert.equal(git(bare.path, 'rev-parse', 'main'), other.revparse('main'));
	});
});

suite('HTTP remotes', () => {
	const root = temporaryDirectory();
	let open, authenticated;
	let source;

	before(async () => {
		source = createRepository();
		commitFiles(source.repository, { 'README.md': '# Upstream\n' }, 'First');
		commitFiles(source.repository, { 'README.md': '# Upstream\n\nSecond\n' }, 'Second');

		for (const name of ['upstream.git', 'rejecting.git']) {
			const bare = Repository.init(join(root, name), { bare: true, initialHead: 'main' });
			bare.setConfig('http.receivepack', true);
			source.repository.createRemote(name, bare.path);
			source.repository.push(name, ['refs/heads/main:refs/heads/main']);
		}

		const hook = join(root, 'rejecting.git', 'hooks', 'pre-receive');
		writeFileSync(hook, '#!/bin/sh\nexit 1\n');
		chmodSync(hook, 0o755);

		open = await serve(root);
		authenticated = await serve(root, 'user:secret');
	});

	after(() => {
		open?.close();
		authenticated?.close();
	});

	test('clone reports progress', () => {
		const progress = [];
		const sideband = [];

		const clone = Repository.clone(`${open.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
			onProgress: update => progress.push(update),
			onSidebandProgress: text => sideband.push(text),
		});

		assert.equal(clone.revparse('HEAD'), source.repository.revparse('HEAD'));
		assert.ok(progress.length > 0);
		assert.equal(progress.at(-1).receivedObjects, progress.at(-1).totalObjects);
		assert.ok(progress.at(-1).receivedBytes > 0);
		assert.ok(sideband.every(text => typeof text == 'string'));
	});

	test('shallow clone', () => {
		const clone = Repository.clone(`${open.url}/upstream.git`, join(temporaryDirectory(), 'clone'), { depth: 1 });
		assert.equal(clone.log().length, 1);
	});

	test('fetch and push', () => {
		const clone = Repository.clone(`${open.url}/upstream.git`, join(temporaryDirectory(), 'clone'));
		clone.setConfig('user.name', 'Clone');
		clone.setConfig('user.email', 'clone@example.com');

		const pushed = commitFiles(clone, { 'pushed.txt': 'pushed\n' }, 'Pushed');
		clone.push('origin', ['refs/heads/main:refs/heads/main']);
		assert.equal(git(join(root, 'upstream.git'), 'rev-parse', 'main'), pushed.id);

		const other = Repository.clone(`${open.url}/upstream.git`, join(temporaryDirectory(), 'other'));
		assert.equal(other.revparse('origin/main'), pushed.id);

		clone.reset('HEAD~1', { mode: 'hard' });
		clone.fetch();
		assert.equal(clone.revparse('origin/main'), pushed.id);
	});

	test('push throws when the remote rejects a reference', () => {
		const clone = Repository.clone(`${open.url}/rejecting.git`, join(temporaryDirectory(), 'clone'));
		clone.setConfig('user.name', 'Clone');
		clone.setConfig('user.email', 'clone@example.com');
		commitFiles(clone, { 'rejected.txt': 'rejected\n' }, 'Rejected');

		assert.throws(() => clone.push('origin', ['refs/heads/main:refs/heads/main']), {
			message: 'The remote rejected refs/heads/main (pre-receive hook declined)',
		});
	});

	test('errors thrown by callbacks propagate unchanged', () => {
		const thrown = new Error('Stop the transfer');

		assert.throws(
			() =>
				Repository.clone(`${open.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
					onProgress() {
						throw thrown;
					},
				}),
			error => error === thrown
		);
	});

	test('credentials are retried until accepted', () => {
		const calls = [];

		const clone = Repository.clone(`${authenticated.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
			onCredentials(...args) {
				calls.push(args);
				return { type: 'userpass', username: 'user', password: calls.length < 2 ? 'wrong' : 'secret' };
			},
		});

		assert.equal(clone.revparse('HEAD'), git(join(root, 'upstream.git'), 'rev-parse', 'main'));
		assert.equal(calls.length, 2);
		assert.deepEqual(calls[0].slice(0, 2), [`${authenticated.url}/upstream.git`, null]);
		assert.ok(calls[0][2].includes('userpass'));
	});

	test('authentication fails when the callback gives up', () => {
		let calls = 0;

		assert.throws(() =>
			Repository.clone(`${authenticated.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
				onCredentials: () => (++calls < 3 ? { type: 'userpass', username: 'user', password: 'wrong' } : null),
			})
		);
		assert.equal(calls, 3);

		assert.throws(() => Repository.clone(`${authenticated.url}/upstream.git`, join(temporaryDirectory(), 'clone')));
	});

	test('errors thrown by the credentials callback propagate', () => {
		const thrown = new Error('No credentials here');

		assert.throws(
			() =>
				Repository.clone(`${authenticated.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
					onCredentials() {
						throw thrown;
					},
				}),
			error => error === thrown
		);
	});

	test('invalid credentials are rejected', () => {
		const clone = onCredentials =>
			Repository.clone(`${authenticated.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
				onCredentials,
			});

		assert.throws(() => clone(() => ({ type: 'userpass', username: 'user' })), {
			name: 'TypeError',
			message: "Credential.password is required for 'userpass' credentials",
		});
		assert.throws(() => clone(() => ({ type: 'token' })), {
			name: 'TypeError',
			message: /^Credential.type must be one of/,
		});
	});
});
