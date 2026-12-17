import type {
	BlameHunk,
	Branch,
	CherryPickResult,
	Commit,
	Diff,
	MergeResult,
	Reference,
	Remote,
	RebaseResult,
	RepositoryState,
	Signature,
	StashEntry,
	StatusEntry,
	Submodule,
	Tag,
	TreeEntry,
	Worktree,
} from './data.js';
import type {
	AddOptions,
	AddSubmoduleOptions,
	AddWorktreeOptions,
	ApplyStashOptions,
	BlameOptions,
	BranchesOptions,
	CheckoutOptions,
	CherryPickOptions,
	CloneOptions,
	CommitOptions,
	ContinueRebaseOptions,
	CreateBranchOptions,
	DeleteReferenceOptions,
	DiffOptions,
	FetchOptions,
	InitOptions,
	InitSubmoduleOptions,
	LogOptions,
	MergeOptions,
	OpenOptions,
	PruneWorktreeOptions,
	PushOptions,
	RebaseOptions,
	RenameBranchOptions,
	ResetOptions,
	SetReferenceOptions,
	SetRemoteUrlOptions,
	StashOptions,
	StatusOptions,
	TagOptions,
	UpdateSubmoduleOptions,
} from './options.js';

/**
 * A git repository.
 * Methods that use the network or can take a long time return promises and run on another thread; the rest are synchronous.
 * Revisions are anything `git rev-parse` accepts, such as `HEAD~2`, `main`, `v1.0^{tree}` or `HEAD:path/to/file`.
 */
export declare class Repository {
	/**
	 * Opens the repository at `path`
	 */
	constructor(path: string, options?: OpenOptions);

	/**
	 * Creates a repository at `path`, creating missing directories
	 */
	static init(path: string, options?: InitOptions): Repository;

	static clone(url: string, path: string, options?: CloneOptions): Promise<Repository>;

	/**
	 * Finds the repository containing `path`, returning the path of its git directory or null when there is none
	 */
	static discover(path: string): string | null;

	/**
	 * The path of the git directory
	 */
	readonly path: string;

	/**
	 * The path of the working directory, or null for a bare repository
	 */
	readonly workdir: string | null;

	readonly isBare: boolean;

	/**
	 * Whether the repository has no references and HEAD points to the unborn default branch from `init.defaultBranch`
	 */
	readonly isEmpty: boolean;

	readonly isHeadDetached: boolean;

	/**
	 * Whether HEAD points to a branch with no commits
	 */
	readonly isHeadUnborn: boolean;

	/**
	 * The operation in progress, such as a merge
	 */
	readonly state: RepositoryState;

	/**
	 * Whether this is a linked worktree of another repository
	 */
	readonly isWorktree: boolean;

	/**
	 * Frees the repository. Using it afterwards throws.
	 */
	close(): void;

	[Symbol.dispose](): void;

	/**
	 * Resolves a revision to an object id
	 */
	revparse(spec: string): string;

	getCommit(spec: string): Commit;

	/**
	 * Lists commits reachable from `from`, like `git log`
	 */
	log(options?: LogOptions): Commit[];

	/**
	 * Whether `ancestor` is reachable from `descendant`, counting a commit as its own ancestor
	 */
	isAncestor(ancestor: string, descendant: string): boolean;

	/**
	 * Lists the entries of a tree, such as `HEAD^{tree}` or `HEAD:src`
	 */
	getTree(spec: string): TreeEntry[];

	/**
	 * Reads the contents of a blob, such as `HEAD:README.md`
	 */
	readBlob(spec: string): Buffer;

	/**
	 * The reference HEAD resolves to, or null when HEAD is unborn
	 */
	head(): Reference | null;

	/**
	 * Looks up a reference by its full or short name, returning null when there is none
	 */
	getReference(name: string): Reference | null;

	/**
	 * Lists references, optionally only those matching `glob`, such as `refs/tags/*`
	 */
	references(glob?: string): Reference[];

	/**
	 * Creates or updates a reference by its full name to point to `target`, throwing `EMODIFIED` or `EEXISTS`
	 * when `expect` does not match
	 */
	setReference(name: string, target: string, options?: SetReferenceOptions): Reference;

	/**
	 * Deletes a reference by its full name, returning whether it existed, and throwing `EMODIFIED` when `expect`
	 * does not match
	 */
	deleteReference(name: string, options?: DeleteReferenceOptions): boolean;

	branches(options?: BranchesOptions): Branch[];

	/**
	 * Creates a local branch pointing to `target`, which defaults to HEAD
	 */
	createBranch(name: string, target?: string, options?: CreateBranchOptions): Branch;

	deleteBranch(name: string): void;

	renameBranch(name: string, newName: string, options?: RenameBranchOptions): Branch;

	/**
	 * Sets the upstream of a local branch, such as `origin/main`, or unsets it with null
	 */
	setUpstream(branch: string, upstream: string | null): void;

	/**
	 * Lists tags, optionally only those whose name matches the glob `pattern`
	 */
	tags(pattern?: string): Tag[];

	/**
	 * Creates a tag pointing to `target`, which defaults to HEAD
	 */
	createTag(name: string, target?: string, options?: TagOptions): Tag;

	deleteTag(name: string): void;

	/**
	 * Lists files that differ between HEAD, the index and the working directory, like `git status`
	 */
	status(options?: StatusOptions): StatusEntry[];

	/**
	 * Stages new, modified and deleted files matching the pathspecs, like `git add --all`
	 */
	add(paths: string[], options?: AddOptions): void;

	/**
	 * Resets index entries matching the pathspecs to HEAD, like `git restore --staged`
	 */
	unstage(paths: string[]): void;

	/**
	 * Commits the index. During a merge, the merged commits become additional parents and the merge state is cleared.
	 */
	commit(options: CommitOptions): Commit;

	/**
	 * Checks out a local branch, or detaches HEAD at any other revision
	 */
	checkout(spec: string, options?: CheckoutOptions): void;

	/**
	 * Moves the current branch to `spec`, like `git reset`
	 */
	reset(spec: string, options?: ResetOptions): void;

	/**
	 * Merges `spec` into HEAD.
	 * A merge that is not a fast-forward is left in the index and working directory for `commit`.
	 */
	merge(spec: string, options?: MergeOptions): MergeResult;

	diff(options?: DiffOptions): Diff;

	remotes(): Remote[];

	getRemote(name: string): Remote | null;

	createRemote(name: string, url: string): Remote;

	deleteRemote(name: string): void;

	setRemoteUrl(name: string, url: string, options?: SetRemoteUrlOptions): void;

	/**
	 * Fetches from a remote, which defaults to `origin`
	 */
	fetch(remote?: string, options?: FetchOptions): Promise<void>;

	/**
	 * Pushes refspecs such as `refs/heads/main:refs/heads/main`, rejecting with a `PushError` if any reference is
	 * rejected
	 */
	push(remote: string, refspecs: string[], options?: PushOptions): Promise<void>;

	/**
	 * Reads a configuration value from any level, returning null when it is not set
	 */
	getConfig(name: string): string | null;

	/**
	 * Writes a configuration value to the repository's configuration
	 */
	setConfig(name: string, value: string | number | boolean): void;

	/**
	 * Removes a configuration value, returning whether it was set
	 */
	deleteConfig(name: string): boolean;

	/**
	 * The signature from `user.name` and `user.email`, or null when they are not configured
	 */
	defaultSignature(): Signature | null;

	/**
	 * Saves local changes to the stash and reverts them, returning the stash commit's id or null when there is nothing to stash
	 */
	stash(options?: StashOptions): string | null;

	/**
	 * Lists stashed changes, most recent first
	 */
	stashes(): StashEntry[];

	/**
	 * Applies a stash entry by position, which defaults to the most recent, keeping it in the stash.
	 * A revision is applied as a stash commit, which need not be in the stash list.
	 */
	applyStash(stash?: number | string, options?: ApplyStashOptions): void;

	/**
	 * Applies a stash entry, which defaults to the most recent, and removes it from the stash
	 */
	popStash(index?: number, options?: ApplyStashOptions): void;

	dropStash(index?: number): void;

	/**
	 * Finds the commit that last changed each line of a file
	 */
	blame(path: string, options?: BlameOptions): Promise<BlameHunk[]>;

	/**
	 * Replays the current branch's commits that are not in `upstream` on top of it, stopping at the first conflict
	 */
	rebase(upstream: string, options?: RebaseOptions): RebaseResult;

	/**
	 * Commits the resolved operation of a stopped rebase and replays the rest
	 */
	continueRebase(options?: ContinueRebaseOptions): RebaseResult;

	/**
	 * Abandons a rebase in progress, restoring the branch and working directory
	 */
	abortRebase(): void;

	/**
	 * Applies the changes of a commit to HEAD, committing them with the original author and message unless there are conflicts.
	 * Conflicts are left in the index and working directory for `commit`.
	 */
	cherryPick(spec: string, options?: CherryPickOptions): CherryPickResult;

	submodules(): Submodule[];

	getSubmodule(name: string): Submodule | null;

	/**
	 * Clones a repository into `path` and adds it as a submodule, staging `.gitmodules` and the submodule
	 */
	addSubmodule(url: string, path: string, options?: AddSubmoduleOptions): Promise<Submodule>;

	/**
	 * Copies a submodule's URL from `.gitmodules` into the repository's configuration
	 */
	initSubmodule(name: string, options?: InitSubmoduleOptions): void;

	/**
	 * Updates a submodule's remote URL from `.gitmodules`
	 */
	syncSubmodule(name: string): void;

	/**
	 * Clones or fetches a submodule and checks out the commit recorded for it in the index
	 */
	updateSubmodule(name: string, options?: UpdateSubmoduleOptions): Promise<void>;

	openSubmodule(name: string): Repository;

	worktrees(): Worktree[];

	getWorktree(name: string): Worktree | null;

	/**
	 * Creates a linked worktree at `path`
	 */
	addWorktree(name: string, path: string, options?: AddWorktreeOptions): Worktree;

	lockWorktree(name: string, reason?: string): void;

	/**
	 * Unlocks a worktree, returning whether it was locked
	 */
	unlockWorktree(name: string): boolean;

	/**
	 * Removes a worktree's administrative files, which by default only works once its working directory is gone
	 */
	pruneWorktree(name: string, options?: PruneWorktreeOptions): void;

	openWorktree(name: string): Repository;
}
