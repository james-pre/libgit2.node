# libgit2.node

JavaScript bindings for [libgit2](https://libgit2.org).

Methods return plain objects. Local operations are synchronous and anything that uses the network or can take a long time (clone, fetch, push, blame and updating submodules) returns a promise and runs on another thread.

## Installation

```sh
npm install libgit2.node
```

The package links against the system's libgit2 (1.9 or newer).

## Usage

```ts
import { Repository } from 'libgit2.node';
import { writeFileSync } from 'node:fs';

using repository = Repository.init('example', { initialHead: 'main' });

writeFileSync('example/README.md', '# Example\n');
repository.add(['README.md']);

const commit = repository.commit({
	message: 'Initial commit',
	author: { name: 'Example', email: 'example@example.com' },
});

console.log(commit.id, commit.summary);

for (const entry of repository.status()) console.log(entry.path, entry.index, entry.workdir);

console.log(repository.diff({ from: 'HEAD~1', to: 'HEAD' }).patch);
```

Revisions accept anything `git rev-parse` does, such as `HEAD~2`, `v1.0^{tree}` or `HEAD:src/index.js`.

Remote operations take callbacks for credentials and progress, which run on the JS thread while the transfer continues in the background:

```ts
const clone = await Repository.clone('https://example.com/repository.git', 'repository', {
	onCredentials: (url, username, allowed) => ({ type: 'userpass', username: 'user', password: process.env.TOKEN }),
	onProgress: progress => console.log(`${progress.receivedObjects}/${progress.totalObjects}`),
});
```

Async work opens its own handle to the repository, so synchronous calls, and even `close()`, are safe while it runs.

Pushes and reference updates can require references to be at an expected id first, like `git push --force-with-lease` and `git update-ref`, where `null` means the reference must not exist:

```ts
await repository.push('origin', ['+refs/heads/main:refs/wip/main'], { expect: { 'refs/wip/main': null } });
repository.setReference('refs/wip/main', 'main', { expect: previousId });
```

Rejected pushes reject with an error whose `rejections` list each reference and the reason.

Beyond the basics, repositories support stashing, blame, rebasing, cherry-picking, submodules and worktrees.

Errors from libgit2 carry a `code` such as `ENOTFOUND` and an `errorClass` such as `reference`.

## Building

The native addon builds with CMake and needs GCC 16 or newer, for C++26 reflection, and the libgit2 headers:

```sh
git clone --recurse-submodules https://github.com/james-pre/libgit2.node
sudo dnf install cmake gcc-c++ libgit2_1.9-devel pkgconf-pkg-config
npm install
npm run build
npm test
```
