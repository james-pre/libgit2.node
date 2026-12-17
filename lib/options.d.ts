import type { CredentialType, TransferProgress } from './data.js';

export interface OpenOptions {
	/**
	 * Search parent directories for the repository
	 */
	search?: boolean;
	/**
	 * Open the repository as bare, ignoring any working directory
	 */
	bare?: boolean;
}

export interface InitOptions {
	bare?: boolean;
	/**
	 * The branch HEAD points to, instead of `init.defaultBranch`
	 */
	initialHead?: string;
}

export interface SignatureInit {
	name: string;
	email: string;
	/**
	 * The time of the signature, as a `Date` or milliseconds since the Unix epoch. Defaults to now.
	 */
	time?: Date | number;
	/**
	 * Offset from UTC in minutes. Defaults to the local offset without `time`, and to 0 with it.
	 */
	offset?: number;
}

export type Credential =
	| { type: 'userpass'; username: string; password: string }
	| { type: 'ssh-agent'; username: string }
	| { type: 'ssh-key'; username: string; publicKey?: string; privateKey: string; passphrase?: string }
	| { type: 'ssh-memory'; username: string; publicKey?: string; privateKey: string; passphrase?: string }
	| { type: 'username'; username: string }
	| { type: 'default' };

export interface RemoteCallbacks {
	/**
	 * Called when the remote asks for credentials, and again when it rejects them.
	 * `privateKey` and `publicKey` are file paths for `ssh-key` and key contents for `ssh-memory`.
	 * Return null to stop authenticating.
	 */
	onCredentials?(url: string, username: string | null, allowed: CredentialType[]): Credential | null | undefined;
	onProgress?(progress: TransferProgress): void;
	/**
	 * Called with progress text sent by the remote
	 */
	onSidebandProgress?(text: string): void;
}

export interface CloneOptions extends RemoteCallbacks {
	bare?: boolean;
	/**
	 * The branch to check out, instead of the remote's default branch
	 */
	branch?: string;
	/**
	 * The number of commits to fetch, for a shallow clone
	 */
	depth?: number;
}

export interface FetchOptions extends RemoteCallbacks {
	/**
	 * Refspecs to fetch, instead of the remote's configured refspecs
	 */
	refspecs?: string[];
	/**
	 * Remove remote-tracking references that no longer exist on the remote. Defaults to the `fetch.prune` setting.
	 */
	prune?: boolean;
	/**
	 * Which tags to fetch. Defaults to the remote's `tagOpt` setting.
	 */
	tags?: 'auto' | 'all' | 'none';
	depth?: number;
}

export interface PushOptions extends RemoteCallbacks {
	/**
	 * Expected ids of remote references by full name, where null means the reference must not exist.
	 * The whole push is rejected before anything is sent if any listed reference is elsewhere.
	 */
	expect?: Record<string, string | null>;
}

export interface SetReferenceOptions {
	/**
	 * The id the reference must currently have, or null if it must not exist yet
	 */
	expect?: string | null;
	/**
	 * The reflog message
	 */
	message?: string;
}

export interface DeleteReferenceOptions {
	/**
	 * The id the reference must currently have, or null if it must not exist
	 */
	expect?: string | null;
}

export interface LogOptions {
	/**
	 * Revisions to start from. Defaults to HEAD.
	 */
	from?: string[];
	/**
	 * Revisions whose history is excluded
	 */
	hide?: string[];
	order?: 'none' | 'time' | 'topological';
	reverse?: boolean;
	firstParent?: boolean;
	limit?: number;
}

export interface BranchesOptions {
	type?: 'local' | 'remote' | 'all';
}

export interface CreateBranchOptions {
	/**
	 * Overwrite an existing branch
	 */
	force?: boolean;
}

export interface RenameBranchOptions {
	/**
	 * Overwrite an existing branch with the new name
	 */
	force?: boolean;
}

export interface TagOptions {
	/**
	 * The message of an annotated tag. Without one the tag is lightweight.
	 */
	message?: string;
	/**
	 * Defaults to the configured `user.name` and `user.email`
	 */
	tagger?: SignatureInit;
	force?: boolean;
}

export interface StatusOptions {
	/**
	 * Include untracked files. Defaults to true.
	 */
	untracked?: boolean;
	ignored?: boolean;
	/**
	 * Detect renames in the index and working directory
	 */
	renames?: boolean;
	paths?: string[];
}

export interface AddOptions {
	/**
	 * Add ignored files
	 */
	force?: boolean;
}

export interface CommitOptions {
	/**
	 * Cleaned up like `git commit`: surrounding whitespace is removed and a trailing newline is added
	 */
	message: string;
	/**
	 * Defaults to the configured `user.name` and `user.email`
	 */
	author?: SignatureInit;
	/**
	 * Defaults to the configured `user.name` and `user.email`, or the author when they are not configured
	 */
	committer?: SignatureInit;
	/**
	 * The full name of the reference to update and take the parent commit from, or null to update none. Defaults to HEAD.
	 */
	updateRef?: string | null;
	/**
	 * Allow a commit with the same tree as its parent
	 */
	allowEmpty?: boolean;
}

export interface CheckoutOptions {
	/**
	 * Overwrite local changes
	 */
	force?: boolean;
}

export interface ResetOptions {
	/**
	 * Defaults to `mixed`
	 */
	mode?: 'soft' | 'mixed' | 'hard';
}

export interface MergeOptions {
	/**
	 * Whether to fast-forward when possible, only fast-forward, or always create a merge. Defaults to `allow`.
	 */
	fastForward?: 'allow' | 'only' | 'never';
}

export interface DiffOptions {
	/**
	 * The old revision. Defaults to the index, or HEAD with `cached`.
	 */
	from?: string;
	/**
	 * The new revision, which requires `from`. Defaults to the working directory, or the index with `cached`.
	 */
	to?: string;
	/**
	 * Compare against the index instead of the working directory
	 */
	cached?: boolean;
	paths?: string[];
	/**
	 * @default 3
	 */
	contextLines?: number;
	/**
	 * Include untracked files
	 */
	untracked?: boolean;
	/**
	 * Detect renames
	 */
	renames?: boolean;
	/**
	 * Include the unified patch text. Defaults to true.
	 */
	patch?: boolean;
}

export interface SetRemoteUrlOptions {
	/**
	 * Set the push URL instead of the fetch URL
	 */
	push?: boolean;
}

export interface StashOptions {
	message?: string;
	/**
	 * Defaults to the configured `user.name` and `user.email`
	 */
	stasher?: SignatureInit;
	/**
	 * Leave staged changes in the index
	 */
	keepIndex?: boolean;
	includeUntracked?: boolean;
	includeIgnored?: boolean;
}

export interface ApplyStashOptions {
	/**
	 * Restore which changes were staged, instead of leaving every change unstaged
	 */
	reinstateIndex?: boolean;
}

export interface BlameOptions {
	/**
	 * The newest revision to blame. Defaults to HEAD.
	 */
	from?: string;
	/**
	 * The oldest revision to consider; lines older than it are attributed to it
	 */
	to?: string;
	/**
	 * The first line to blame, counted from 1
	 */
	startLine?: number;
	/**
	 * The last line to blame, counted from 1
	 */
	endLine?: number;
	firstParent?: boolean;
	ignoreWhitespace?: boolean;
	/**
	 * Map names and emails through the repository's mailmap
	 */
	useMailmap?: boolean;
}

export interface RebaseOptions {
	/**
	 * Replay the commits onto this revision instead of `upstream`
	 */
	onto?: string;
	/**
	 * The local branch to rebase. Defaults to the current branch.
	 */
	branch?: string;
	/**
	 * Defaults to the configured `user.name` and `user.email`
	 */
	committer?: SignatureInit;
}

export interface ContinueRebaseOptions {
	/**
	 * Defaults to the configured `user.name` and `user.email`
	 */
	committer?: SignatureInit;
}

export interface CherryPickOptions {
	/**
	 * The parent to diff against when picking a merge commit, counted from 1
	 */
	mainline?: number;
	/**
	 * Commit the result when there are no conflicts. Defaults to true.
	 */
	commit?: boolean;
	/**
	 * Defaults to the configured `user.name` and `user.email`
	 */
	committer?: SignatureInit;
}

export interface AddSubmoduleOptions extends RemoteCallbacks {
	/**
	 * Store the submodule's git directory in the parent's `.git/modules` and link to it. Defaults to true.
	 */
	gitlink?: boolean;
}

export interface InitSubmoduleOptions {
	/**
	 * Overwrite a URL already in the repository's configuration
	 */
	overwrite?: boolean;
}

export interface UpdateSubmoduleOptions extends RemoteCallbacks {
	/**
	 * Initialize the submodule first if it is not initialized
	 */
	init?: boolean;
}

export interface AddWorktreeOptions {
	/**
	 * An existing local branch to check out, instead of creating a branch named after the worktree from HEAD
	 */
	branch?: string;
	lock?: boolean;
}

export interface PruneWorktreeOptions {
	/**
	 * Prune the worktree even if it is valid
	 */
	valid?: boolean;
	/**
	 * Prune the worktree even if it is locked
	 */
	locked?: boolean;
	/**
	 * Also delete the worktree's working directory
	 */
	workingTree?: boolean;
}
