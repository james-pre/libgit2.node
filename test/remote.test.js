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

	test('clone', async () => {
		const upstream = upstreamRepository();
		const clone = await Repository.clone(upstream.path, join(temporaryDirectory(), 'clone'));

		assert.equal(clone.revparse('HEAD'), upstream.repository.revparse('HEAD'));
		assert.equal(clone.head().name, 'refs/heads/main');
		assert.equal(clone.branches()[0].upstream, 'origin/main');
		assert.deepEqual(
			clone.branches({ type: 'remote' }).map(branch => branch.shorthand),
			['origin/HEAD', 'origin/develop', 'origin/main']
		);
		assert.equal(clone.readBlob('HEAD:README.md').toString(), '# Upstream\n');

		const bare = await Repository.clone(upstream.path, join(temporaryDirectory(), 'bare'), {
			bare: true,
			branch: 'develop',
		});
		assert.equal(bare.isBare, true);
		assert.equal(bare.head().name, 'refs/heads/develop');
	});

	test('fetch', async () => {
		const upstream = upstreamRepository();
		const clone = await Repository.clone(upstream.path, join(temporaryDirectory(), 'clone'));

		const update = commitFiles(upstream.repository, { 'new.txt': 'new\n' }, 'Update');
		upstream.repository.createTag('v1');
		upstream.repository.deleteBranch('develop');

		await clone.fetch('origin', { prune: true, tags: 'all' });

		assert.equal(clone.revparse('origin/main'), update.id);
		assert.equal(clone.revparse('main'), upstream.repository.revparse('HEAD~1'));
		assert.equal(clone.getReference('refs/remotes/origin/develop'), null);
		assert.deepEqual(
			clone.tags().map(tag => tag.name),
			['v1']
		);

		assert.deepEqual(clone.merge('origin/main'), { type: 'fast-forward', conflicts: [] });
		assert.equal(clone.revparse('HEAD'), update.id);

		await assert.rejects(clone.fetch('missing'), { code: 'ENOTFOUND' });
	});

	test('invalid options reject instead of throwing', async () => {
		const upstream = upstreamRepository();
		const clone = await Repository.clone(upstream.path, join(temporaryDirectory(), 'clone'));

		const fetching = clone.fetch('origin', { tags: 'some' });
		assert.ok(fetching instanceof Promise);
		await assert.rejects(fetching, { name: 'TypeError', message: /^FetchOptions.tags must be one of/ });

		await assert.rejects(Repository.clone(5), { name: 'TypeError', message: 'url must be a string, got number' });
		await assert.rejects(clone.push('origin', 'refs/heads/main'), { name: 'TypeError' });
	});

	test('fetches on one repository can run together, alongside synchronous calls', async () => {
		const upstream = upstreamRepository();
		const clone = await Repository.clone(upstream.path, join(temporaryDirectory(), 'clone'));
		const update = commitFiles(upstream.repository, { 'new.txt': 'new\n' }, 'Update');

		const fetches = Promise.all([clone.fetch(), clone.fetch('origin', { refspecs: ['refs/heads/develop'] })]);
		assert.equal(clone.head().name, 'refs/heads/main');
		await fetches;

		assert.equal(clone.revparse('origin/main'), update.id);
	});

	test('closing a repository does not affect its pending operations', async () => {
		const upstream = upstreamRepository();
		const clone = await Repository.clone(upstream.path, join(temporaryDirectory(), 'clone'));
		const update = commitFiles(upstream.repository, { 'new.txt': 'new\n' }, 'Update');

		const path = clone.path;
		const fetching = clone.fetch();
		clone.close();
		await fetching;

		assert.equal(new Repository(path).revparse('origin/main'), update.id);
	});

	test('push', async () => {
		const upstream = upstreamRepository();
		const bare = Repository.init(join(temporaryDirectory(), 'bare.git'), { bare: true });
		upstream.repository.createRemote('origin', bare.path);

		await upstream.repository.push('origin', [
			'refs/heads/main:refs/heads/main',
			'refs/heads/develop:refs/heads/develop',
		]);

		assert.equal(git(bare.path, 'rev-parse', 'main'), upstream.repository.revparse('main'));
		assert.equal(git(bare.path, 'rev-parse', 'develop'), upstream.repository.revparse('develop'));
	});

	test('push refuses to overwrite commits that are not present locally', async () => {
		const upstream = upstreamRepository();
		const bare = Repository.init(join(temporaryDirectory(), 'bare.git'), { bare: true, initialHead: 'main' });
		upstream.repository.createRemote('origin', bare.path);
		await upstream.repository.push('origin', ['refs/heads/main:refs/heads/main']);

		const other = await Repository.clone(bare.path, join(temporaryDirectory(), 'other'));
		other.setConfig('user.name', 'Other');
		other.setConfig('user.email', 'other@example.com');
		commitFiles(other, { 'other.txt': 'other\n' }, 'Other');
		await other.push('origin', ['refs/heads/main:refs/heads/main']);

		commitFiles(upstream.repository, { 'diverged.txt': 'diverged\n' }, 'Diverged');

		await assert.rejects(upstream.repository.push('origin', ['refs/heads/main:refs/heads/main']), {
			message: /not present locally/,
		});
		assert.equal(git(bare.path, 'rev-parse', 'main'), other.revparse('main'));
	});

	test('push with expected remote ids', async () => {
		const upstream = upstreamRepository();
		const bare = Repository.init(join(temporaryDirectory(), 'bare.git'), { bare: true, initialHead: 'main' });
		upstream.repository.createRemote('origin', bare.path);
		const { repository } = upstream;
		const first = repository.revparse('main');

		await repository.push('origin', ['+refs/heads/main:refs/wip/main'], { expect: { 'refs/wip/main': null } });
		assert.equal(git(bare.path, 'rev-parse', 'refs/wip/main'), first);

		const second = commitFiles(repository, { 'second.txt': 'second\n' }, 'Second').id;

		const stale = await repository
			.push('origin', ['+refs/heads/main:refs/wip/main'], { expect: { 'refs/wip/main': null } })
			.catch(error => error);
		assert.equal(stale.message, 'Rejected refs/wip/main (stale info)');
		assert.deepEqual(stale.rejections, [{ reference: 'refs/wip/main', reason: 'stale info' }]);

		await assert.rejects(
			repository.push('origin', ['+refs/heads/main:refs/wip/main', 'refs/heads/main:refs/heads/main'], {
				expect: { 'refs/wip/main': second },
			}),
			{ rejections: [{ reference: 'refs/wip/main', reason: 'stale info' }] }
		);
		assert.equal(git(bare.path, 'rev-parse', 'refs/wip/main'), first);
		assert.throws(() => git(bare.path, 'rev-parse', '--verify', '--quiet', 'refs/heads/main'));

		await repository.push('origin', ['+refs/heads/main:refs/wip/main'], { expect: { 'refs/wip/main': first } });
		assert.equal(git(bare.path, 'rev-parse', 'refs/wip/main'), second);

		await assert.rejects(repository.push('origin', [':refs/wip/main'], { expect: { 'refs/wip/main': first } }), {
			message: 'Rejected refs/wip/main (stale info)',
		});
		await repository.push('origin', [':refs/wip/main'], { expect: { 'refs/wip/main': second } });
		assert.throws(() => git(bare.path, 'rev-parse', '--verify', '--quiet', 'refs/wip/main'));
	});

	test('push rejects invalid expectations', async () => {
		const upstream = upstreamRepository();

		await assert.rejects(upstream.repository.push('origin', [], { expect: { main: null } }), {
			name: 'TypeError',
			message: "PushOptions.expect keys must be full reference names, got 'main'",
		});
		await assert.rejects(upstream.repository.push('origin', [], { expect: { 'refs/wip/main': 'abc' } }), {
			name: 'TypeError',
			message: `PushOptions.expect["refs/wip/main"] must be a full object id, got 'abc'`,
		});
		await assert.rejects(upstream.repository.push('origin', [], { expect: ['refs/wip/main'] }), {
			name: 'TypeError',
			message: 'PushOptions.expect must be an object, got array',
		});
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
			await source.repository.push(name, ['refs/heads/main:refs/heads/main']);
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

	test('clone reports progress without blocking the event loop', async () => {
		const progress = [];
		const sideband = [];
		let ticks = 0;
		const ticker = setInterval(() => ticks++, 1);

		const cloning = Repository.clone(`${open.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
			onProgress: update => progress.push(update),
			onSidebandProgress: text => sideband.push(text),
		});
		await new Promise(resolve => setTimeout(resolve, 5));
		const clone = await cloning;
		clearInterval(ticker);

		assert.ok(ticks > 0);
		assert.equal(clone.revparse('HEAD'), source.repository.revparse('HEAD'));
		assert.ok(progress.length > 0);
		assert.equal(progress.at(-1).receivedObjects, progress.at(-1).totalObjects);
		assert.ok(progress.at(-1).receivedBytes > 0);
		assert.ok(sideband.every(text => typeof text == 'string'));
	});

	test('shallow clone', async () => {
		const clone = await Repository.clone(`${open.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
			depth: 1,
		});
		assert.equal(clone.log().length, 1);
	});

	test('fetch and push', async () => {
		const clone = await Repository.clone(`${open.url}/upstream.git`, join(temporaryDirectory(), 'clone'));
		clone.setConfig('user.name', 'Clone');
		clone.setConfig('user.email', 'clone@example.com');

		const pushed = commitFiles(clone, { 'pushed.txt': 'pushed\n' }, 'Pushed');
		await clone.push('origin', ['refs/heads/main:refs/heads/main']);
		assert.equal(git(join(root, 'upstream.git'), 'rev-parse', 'main'), pushed.id);

		const other = await Repository.clone(`${open.url}/upstream.git`, join(temporaryDirectory(), 'other'));
		assert.equal(other.revparse('origin/main'), pushed.id);

		clone.reset('HEAD~1', { mode: 'hard' });
		await clone.fetch();
		assert.equal(clone.revparse('origin/main'), pushed.id);
	});

	test('push rejects when the remote rejects a reference', async () => {
		const clone = await Repository.clone(`${open.url}/rejecting.git`, join(temporaryDirectory(), 'clone'));
		clone.setConfig('user.name', 'Clone');
		clone.setConfig('user.email', 'clone@example.com');
		commitFiles(clone, { 'rejected.txt': 'rejected\n' }, 'Rejected');

		await assert.rejects(clone.push('origin', ['refs/heads/main:refs/heads/main']), {
			message: 'Rejected refs/heads/main (pre-receive hook declined)',
			rejections: [{ reference: 'refs/heads/main', reason: 'pre-receive hook declined' }],
		});
	});

	test('errors thrown by callbacks propagate unchanged', async () => {
		const thrown = new Error('Stop the transfer');

		await assert.rejects(
			Repository.clone(`${open.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
				onProgress() {
					throw thrown;
				},
			}),
			error => error === thrown
		);
	});

	test('credentials are retried until accepted', async () => {
		const calls = [];

		const clone = await Repository.clone(`${authenticated.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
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

	test('synchronous calls work from callbacks during a transfer', async () => {
		const clone = await Repository.clone(`${open.url}/upstream.git`, join(temporaryDirectory(), 'clone'));
		clone.createRemote('authenticated', `${authenticated.url}/upstream.git`);
		const heads = [];

		await clone.fetch('authenticated', {
			onCredentials() {
				heads.push(clone.head().shorthand);
				return { type: 'userpass', username: 'user', password: 'secret' };
			},
		});

		assert.deepEqual(heads, ['main']);
		assert.equal(clone.revparse('authenticated/main'), clone.revparse('origin/main'));
	});

	test('authentication fails when the callback gives up', async () => {
		let calls = 0;

		await assert.rejects(
			Repository.clone(`${authenticated.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
				onCredentials: () => (++calls < 3 ? { type: 'userpass', username: 'user', password: 'wrong' } : null),
			})
		);
		assert.equal(calls, 3);

		await assert.rejects(
			Repository.clone(`${authenticated.url}/upstream.git`, join(temporaryDirectory(), 'clone'))
		);
	});

	test('errors thrown by the credentials callback propagate', async () => {
		const thrown = new Error('No credentials here');

		await assert.rejects(
			Repository.clone(`${authenticated.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
				onCredentials() {
					throw thrown;
				},
			}),
			error => error === thrown
		);
	});

	test('invalid credentials are rejected', async () => {
		const clone = onCredentials =>
			Repository.clone(`${authenticated.url}/upstream.git`, join(temporaryDirectory(), 'clone'), {
				onCredentials,
			});

		await assert.rejects(
			clone(() => ({ type: 'userpass', username: 'user' })),
			{ name: 'TypeError', message: "Credential.password is required for 'userpass' credentials" }
		);
		await assert.rejects(
			clone(() => ({ type: 'token' })),
			{ name: 'TypeError', message: /^Credential.type must be one of/ }
		);
	});
});
