import { execFileSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { after } from 'node:test';
import { Repository } from '../lib/index.js';

const directories = [];

after(() => {
	for (const directory of directories) rmSync(directory, { recursive: true, force: true });
});

export function temporaryDirectory() {
	const directory = mkdtempSync(join(tmpdir(), 'libgit2-node-'));
	directories.push(directory);
	return directory;
}

export const author = {
	name: 'Test Author',
	email: 'author@example.com',
	time: new Date('2026-01-02T03:04:05Z'),
	offset: 60,
};

/**
 * Creates a repository with `main` as its initial branch and a configured user
 */
export function createRepository(options = {}) {
	const path = temporaryDirectory();
	const repository = Repository.init(path, { initialHead: 'main', ...options });
	repository.setConfig('user.name', 'Test User');
	repository.setConfig('user.email', 'user@example.com');
	return { path, repository };
}

export function writeFile(root, path, content) {
	mkdirSync(dirname(join(root, path)), { recursive: true });
	writeFileSync(join(root, path), content);
}

export function commitFiles(repository, files, message = 'Commit') {
	for (const [path, content] of Object.entries(files)) writeFile(repository.workdir, path, content);
	repository.add(Object.keys(files));
	return repository.commit({ message });
}

/**
 * Runs the git CLI without the user's global or system configuration
 */
export function git(cwd, ...args) {
	return execFileSync('git', args, {
		cwd,
		encoding: 'utf8',
		env: { ...process.env, GIT_CONFIG_GLOBAL: '/dev/null', GIT_CONFIG_NOSYSTEM: '1' },
	}).trimEnd();
}
