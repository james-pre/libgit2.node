import assert from 'node:assert/strict';
import { suite, test } from 'node:test';
import { author, commitFiles, createRepository, git } from './helpers.js';

suite('references', () => {
	test('head and getReference', () => {
		const { repository } = createRepository();
		const commit = commitFiles(repository, { 'a.txt': 'a\n' });

		assert.deepEqual(repository.head(), {
			name: 'refs/heads/main',
			shorthand: 'main',
			type: 'direct',
			target: commit.id,
			id: commit.id,
		});
		assert.deepEqual(repository.getReference('main'), repository.head());
		assert.deepEqual(repository.getReference('HEAD'), {
			name: 'HEAD',
			shorthand: 'HEAD',
			type: 'symbolic',
			target: 'refs/heads/main',
			id: commit.id,
		});
		assert.equal(repository.getReference('missing'), null);
	});

	test('references', () => {
		const { repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });
		repository.createBranch('feature');
		repository.createTag('v1');

		assert.deepEqual(
			repository
				.references()
				.map(reference => reference.name)
				.sort(),
			['refs/heads/feature', 'refs/heads/main', 'refs/tags/v1']
		);
		assert.deepEqual(
			repository.references('refs/tags/*').map(reference => reference.name),
			['refs/tags/v1']
		);
	});
});

suite('reference updates', () => {
	test('create, update and delete', () => {
		const { path, repository } = createRepository();
		const first = commitFiles(repository, { 'a.txt': 'a\n' }, 'First').id;
		const second = commitFiles(repository, { 'b.txt': 'b\n' }, 'Second').id;

		assert.deepEqual(repository.setReference('refs/wip/main', first, { message: 'Saved' }), {
			name: 'refs/wip/main',
			shorthand: 'wip/main',
			type: 'direct',
			target: first,
			id: first,
		});
		assert.equal(git(path, 'rev-parse', 'refs/wip/main'), first);

		repository.setReference('refs/wip/main', 'main');
		assert.equal(git(path, 'rev-parse', 'refs/wip/main'), second);

		assert.equal(repository.deleteReference('refs/wip/main'), true);
		assert.equal(repository.deleteReference('refs/wip/main'), false);
		assert.equal(repository.getReference('refs/wip/main'), null);
	});

	test('expected ids', () => {
		const { repository } = createRepository();
		const first = commitFiles(repository, { 'a.txt': 'a\n' }, 'First').id;
		const second = commitFiles(repository, { 'b.txt': 'b\n' }, 'Second').id;

		repository.setReference('refs/wip/main', first, { expect: null });
		assert.throws(() => repository.setReference('refs/wip/main', second, { expect: null }), { code: 'EEXISTS' });
		assert.throws(() => repository.setReference('refs/wip/main', second, { expect: second }), {
			code: 'EMODIFIED',
		});

		repository.setReference('refs/wip/main', second, { expect: first });
		assert.equal(repository.revparse('refs/wip/main'), second);

		assert.throws(() => repository.deleteReference('refs/wip/main', { expect: first }), { code: 'EMODIFIED' });
		assert.throws(() => repository.deleteReference('refs/wip/main', { expect: null }), { code: 'EMODIFIED' });
		assert.equal(repository.deleteReference('refs/wip/main', { expect: second }), true);

		assert.equal(repository.deleteReference('refs/wip/main', { expect: null }), false);
		assert.throws(() => repository.deleteReference('refs/wip/main', { expect: second }), { code: 'EMODIFIED' });

		assert.throws(() => repository.setReference('refs/wip/main', first, { expect: 'abc' }), {
			name: 'TypeError',
			message: "SetReferenceOptions.expect must be a full object id, got 'abc'",
		});
		assert.throws(() => repository.setReference('refs/wip/main', first, { expect: 5 }), {
			name: 'TypeError',
			message: 'SetReferenceOptions.expect must be an object id or null, got number',
		});
	});
});

suite('branches', () => {
	test('create, list, rename and delete', () => {
		const { path, repository } = createRepository();
		const first = commitFiles(repository, { 'a.txt': 'a\n' });
		const second = commitFiles(repository, { 'a.txt': 'b\n' });

		const feature = repository.createBranch('feature', 'HEAD~1');
		assert.equal(feature.id, first.id);
		assert.equal(feature.isHead, false);
		assert.equal(feature.isRemote, false);
		assert.equal(feature.upstream, null);

		assert.throws(() => repository.createBranch('feature'), { code: 'EEXISTS' });
		assert.equal(repository.createBranch('feature', 'HEAD', { force: true }).id, second.id);

		assert.deepEqual(
			repository.branches().map(branch => [branch.shorthand, branch.isHead]),
			[
				['feature', false],
				['main', true],
			]
		);

		const renamed = repository.renameBranch('feature', 'topic');
		assert.equal(renamed.name, 'refs/heads/topic');
		assert.equal(git(path, 'branch', '--format=%(refname:short)'), 'main\ntopic');

		repository.deleteBranch('topic');
		assert.throws(() => repository.deleteBranch('topic'), { code: 'ENOTFOUND' });
		assert.throws(() => repository.deleteBranch('main'), { errorClass: 'reference' });
		assert.throws(() => repository.branches({ type: 'tracking' }), { name: 'TypeError' });
	});

	test('upstream', () => {
		const { repository } = createRepository();
		const commit = commitFiles(repository, { 'a.txt': 'a\n' });

		repository.createRemote('origin', 'https://example.com/repository.git');
		git(repository.workdir, 'update-ref', 'refs/remotes/origin/main', commit.id);

		repository.setUpstream('main', 'origin/main');
		assert.equal(repository.branches()[0].upstream, 'origin/main');
		assert.equal(repository.getConfig('branch.main.remote'), 'origin');

		const remote = repository.branches({ type: 'remote' });
		assert.deepEqual(
			remote.map(branch => [branch.name, branch.isRemote, branch.upstream]),
			[['refs/remotes/origin/main', true, null]]
		);
		assert.equal(repository.branches({ type: 'all' }).length, 2);

		repository.setUpstream('main', null);
		assert.equal(repository.branches()[0].upstream, null);
	});

	test('branches whose upstream remote is a URL have no upstream', () => {
		const { repository } = createRepository();
		commitFiles(repository, { 'a.txt': 'a\n' });
		repository.createBranch('other');

		repository.setConfig('branch.other.remote', 'https://example.com/fork.git');
		repository.setConfig('branch.other.merge', 'refs/heads/other');

		assert.deepEqual(
			repository.branches().map(branch => [branch.shorthand, branch.upstream]),
			[
				['main', null],
				['other', null],
			]
		);
	});
});

suite('tags', () => {
	test('lightweight and annotated tags', () => {
		const { path, repository } = createRepository();
		const commit = commitFiles(repository, { 'a.txt': 'a\n' });

		const lightweight = repository.createTag('v1');
		assert.deepEqual(lightweight, {
			name: 'v1',
			id: commit.id,
			target: commit.id,
			annotated: false,
			message: null,
			tagger: null,
		});

		const annotated = repository.createTag('v2', 'HEAD', { message: 'Release 2', tagger: author });
		assert.equal(annotated.annotated, true);
		assert.notEqual(annotated.id, commit.id);
		assert.equal(annotated.target, commit.id);
		assert.equal(annotated.message, 'Release 2\n');
		assert.deepEqual(annotated.tagger, author);
		assert.equal(git(path, 'cat-file', '-t', 'v2'), 'tag');
		assert.equal(git(path, 'rev-parse', 'v2^{commit}'), commit.id);

		assert.equal(repository.createTag('v3', 'HEAD', { message: 'Default tagger' }).tagger.name, 'Test User');

		assert.deepEqual(
			repository.tags().map(tag => tag.name),
			['v1', 'v2', 'v3']
		);
		assert.deepEqual(
			repository.tags('v[12]').map(tag => tag.name),
			['v1', 'v2']
		);

		assert.throws(() => repository.createTag('v1'), { code: 'EEXISTS' });
		assert.throws(() => repository.createTag('v4', 'HEAD', { tagger: author }), { name: 'TypeError' });

		repository.deleteTag('v1');
		assert.deepEqual(
			repository.tags().map(tag => tag.name),
			['v2', 'v3']
		);
	});
});
