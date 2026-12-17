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

export type PushOptions = RemoteCallbacks;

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
