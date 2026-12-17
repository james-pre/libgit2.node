export type Feature = 'threads' | 'https' | 'ssh' | 'nsec';

export type ObjectType = 'commit' | 'tree' | 'blob' | 'tag' | 'unknown';

export type RepositoryState =
	| 'none'
	| 'merge'
	| 'revert'
	| 'revert-sequence'
	| 'cherry-pick'
	| 'cherry-pick-sequence'
	| 'bisect'
	| 'rebase'
	| 'rebase-interactive'
	| 'rebase-merge'
	| 'apply-mailbox'
	| 'apply-mailbox-or-rebase';

export interface Signature {
	name: string;
	email: string;
	time: Date;
	/**
	 * Offset from UTC in minutes
	 */
	offset: number;
}

export interface Commit {
	id: string;
	tree: string;
	parents: string[];
	author: Signature;
	committer: Signature;
	/**
	 * The full message, including the trailing newline
	 */
	message: string;
	/**
	 * The first paragraph of the message, joined into one line
	 */
	summary: string;
	/**
	 * The message after the summary, or null when there is none
	 */
	body: string | null;
}

export interface TreeEntry {
	name: string;
	id: string;
	type: ObjectType;
	/**
	 * The file mode, such as `0o100644` for a regular file
	 */
	mode: number;
}

export interface Reference {
	name: string;
	shorthand: string;
	type: 'direct' | 'symbolic';
	/**
	 * The object id for a direct reference, or the name of the reference a symbolic reference points to
	 */
	target: string;
	/**
	 * The object id the reference resolves to, or null when a symbolic reference points to a missing reference
	 */
	id: string | null;
}

export interface Branch extends Reference {
	isHead: boolean;
	isRemote: boolean;
	/**
	 * The shorthand name of the upstream branch, such as `origin/main`
	 */
	upstream: string | null;
}

export interface Tag {
	name: string;
	/**
	 * The id of the tag object for annotated tags, or of the tagged object for lightweight tags
	 */
	id: string;
	target: string;
	annotated: boolean;
	message: string | null;
	tagger: Signature | null;
}

export type FileStatus = 'new' | 'modified' | 'deleted' | 'renamed' | 'typechange' | 'unreadable';

export interface StatusEntry {
	path: string;
	/**
	 * The path before a rename, when the file was renamed
	 */
	oldPath: string | null;
	/**
	 * The change staged in the index, relative to HEAD
	 */
	index: Exclude<FileStatus, 'unreadable'> | null;
	/**
	 * The change in the working directory, relative to the index
	 */
	workdir: FileStatus | null;
	ignored: boolean;
	conflicted: boolean;
}

export type DeltaStatus =
	| 'unmodified'
	| 'added'
	| 'deleted'
	| 'modified'
	| 'renamed'
	| 'copied'
	| 'ignored'
	| 'untracked'
	| 'typechange'
	| 'unreadable'
	| 'conflicted';

export interface DiffFile {
	status: DeltaStatus;
	oldPath: string;
	newPath: string;
	oldId: string;
	newId: string;
	binary: boolean;
	insertions: number;
	deletions: number;
}

export interface Diff {
	files: DiffFile[];
	insertions: number;
	deletions: number;
	/**
	 * The diff in unified patch format, or null when `DiffOptions.patch` is false
	 */
	patch: string | null;
}

export interface MergeResult {
	type: 'up-to-date' | 'fast-forward' | 'merge';
	/**
	 * Paths with conflicts left in the index and working directory
	 */
	conflicts: string[];
}

export interface Remote {
	name: string | null;
	url: string | null;
	pushUrl: string | null;
	fetchRefspecs: string[];
	pushRefspecs: string[];
}

export interface BlameHunk {
	/**
	 * The number of lines in the hunk
	 */
	lines: number;
	/**
	 * The first line of the hunk in the blamed version of the file, counted from 1
	 */
	startLine: number;
	/**
	 * The commit that last changed the lines
	 */
	commit: string;
	author: Signature | null;
	committer: Signature | null;
	/**
	 * The first line of the hunk in `originalPath` at `originalCommit`, counted from 1
	 */
	originalStartLine: number;
	originalCommit: string;
	/**
	 * The path of the file in `originalCommit`, which differs after a rename
	 */
	originalPath: string;
	originalAuthor: Signature | null;
	originalCommitter: Signature | null;
	/**
	 * Whether the lines were traced back to the oldest commit considered, either the root or `BlameOptions.to`
	 */
	boundary: boolean;
}

export interface StashEntry {
	/**
	 * The position in the stash list, where 0 is the most recent
	 */
	index: number;
	message: string;
	id: string;
}

export interface RebaseResult {
	/**
	 * `conflicted` leaves the rebase in progress, to resume with `continueRebase` once the conflicts are resolved and staged
	 */
	status: 'completed' | 'conflicted';
	/**
	 * The ids of the commits created by this call
	 */
	commits: string[];
	conflicts: string[];
}

export interface CherryPickResult {
	/**
	 * The new commit, or null when there were conflicts or `CherryPickOptions.commit` was false
	 */
	commit: Commit | null;
	conflicts: string[];
}

export type SubmoduleStatus =
	| 'in-head'
	| 'in-index'
	| 'in-config'
	| 'in-workdir'
	| 'index-added'
	| 'index-deleted'
	| 'index-modified'
	| 'workdir-uninitialized'
	| 'workdir-added'
	| 'workdir-deleted'
	| 'workdir-modified'
	| 'workdir-index-modified'
	| 'workdir-workdir-modified'
	| 'workdir-untracked';

export interface Submodule {
	name: string;
	path: string;
	url: string | null;
	branch: string | null;
	/**
	 * The commit recorded for the submodule in HEAD
	 */
	headId: string | null;
	/**
	 * The commit recorded for the submodule in the index
	 */
	indexId: string | null;
	/**
	 * The commit checked out in the submodule's working directory
	 */
	workdirId: string | null;
	status: SubmoduleStatus[];
}

export interface Worktree {
	name: string;
	path: string;
	locked: boolean;
	lockReason: string | null;
	/**
	 * Whether the worktree's directories still exist and are consistent
	 */
	valid: boolean;
}

export type CredentialType =
	| 'userpass'
	| 'ssh-key'
	| 'ssh-custom'
	| 'default'
	| 'ssh-interactive'
	| 'username'
	| 'ssh-memory';

export interface TransferProgress {
	totalObjects: number;
	indexedObjects: number;
	receivedObjects: number;
	localObjects: number;
	totalDeltas: number;
	indexedDeltas: number;
	receivedBytes: number;
}

export type ErrorCode =
	| 'ERROR'
	| 'ENOTFOUND'
	| 'EEXISTS'
	| 'EAMBIGUOUS'
	| 'EBUFS'
	| 'EUSER'
	| 'EBAREREPO'
	| 'EUNBORNBRANCH'
	| 'EUNMERGED'
	| 'ENONFASTFORWARD'
	| 'EINVALIDSPEC'
	| 'ECONFLICT'
	| 'ELOCKED'
	| 'EMODIFIED'
	| 'EAUTH'
	| 'ECERTIFICATE'
	| 'EAPPLIED'
	| 'EPEEL'
	| 'EEOF'
	| 'EINVALID'
	| 'EUNCOMMITTED'
	| 'EDIRECTORY'
	| 'EMERGECONFLICT'
	| 'PASSTHROUGH'
	| 'EMISMATCH'
	| 'EINDEXDIRTY'
	| 'EAPPLYFAIL'
	| 'EOWNER'
	| 'EUNCHANGED'
	| 'ENOTSUPPORTED'
	| 'EREADONLY';

export interface PushRejection {
	reference: string;
	/**
	 * The remote's reason, or `stale info` when the reference was not at the id in `PushOptions.expect`
	 */
	reason: string;
}

/**
 * The shape of errors thrown when a push rejects references
 */
export interface PushError extends Error {
	rejections: PushRejection[];
}

/**
 * The shape of errors thrown for libgit2 failures
 */
export interface GitError extends Error {
	code: ErrorCode;
	/**
	 * The libgit2 subsystem that failed, such as `reference` or `checkout`
	 */
	errorClass: string;
}
