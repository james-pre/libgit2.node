# libgit2.node

JavaScript bindings for [libgit2](https://libgit2.org).

## Installation

The package builds against the system's libgit2 (1.9 or newer), so its development headers and `pkg-config` need to be installed first:

```sh
sudo dnf install libgit2-devel pkgconf-pkg-config cmake gcc-c++
npm install libgit2.node
```

## Usage

```ts
import * as git from 'libgit2.node';

console.log('libgit2', git.version(), 'with', git.features().join(', '));
```
