// @todo Switch to ESM addon import once `--experimental-addon-modules` is unflagged (see https://github.com/orgs/nodejs/discussions/5127)
// import git from './libgit2.node';
import { createRequire } from 'node:module';

const git = createRequire(import.meta.url)('./libgit2.node');

export const { version, features } = git;
