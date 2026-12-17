# libgit2.node

JavaScript bindings for [libgit2](https://libgit2.org).

Every call is synchronous and returns plain objects, so the API reads like a scripted git session.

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

Remote operations take callbacks for credentials and progress, which run synchronously during the call:

```ts
const clone = Repository.clone('https://example.com/repository.git', 'repository', {
	onCredentials: (url, username, allowed) => ({ type: 'userpass', username: 'user', password: process.env.TOKEN }),
	onProgress: progress => console.log(`${progress.receivedObjects}/${progress.totalObjects}`),
});
```

Errors from libgit2 carry a `code` such as `ENOTFOUND` and an `errorClass` such as `reference`.

## Building

The native addon builds with CMake and needs GCC 16 or newer, for C++26 reflection, and the libgit2 headers:

```sh
git clone --recurse-submodules https://github.com/james-pre/libgit2.node
sudo dnf install cmake gcc-c++ libgit2-devel pkgconf-pkg-config
npm install
npm run build
npm test
```
