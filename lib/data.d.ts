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
