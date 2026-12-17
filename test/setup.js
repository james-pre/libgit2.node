// Gives libgit2 and git an empty home directory so the user's global configuration cannot affect the tests.
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const home = mkdtempSync(join(tmpdir(), 'libgit2-node-home-'));

process.env.HOME = home;
delete process.env.XDG_CONFIG_HOME;

process.on('exit', () => rmSync(home, { recursive: true, force: true }));
