import type {
	Branch,
	Commit,
	Diff,
	MergeResult,
	Reference,
	Remote,
	RepositoryState,
	Signature,
	StatusEntry,
	Tag,
	TreeEntry,
} from './data.js';
import type {
	AddOptions,
	BranchesOptions,
	CheckoutOptions,
	CloneOptions,
	CommitOptions,
	CreateBranchOptions,
	DiffOptions,
	FetchOptions,
	InitOptions,
	LogOptions,
	MergeOptions,
	OpenOptions,
	PushOptions,
	RenameBranchOptions,
	ResetOptions,
	SetRemoteUrlOptions,
	StatusOptions,
	TagOptions,
} from './options.js';

/**
 * A git repository. Every method runs synchronously.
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

	static clone(url: string, path: string, options?: CloneOptions): Repository;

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
	fetch(remote?: string, options?: FetchOptions): void;

	/**
	 * Pushes refspecs such as `refs/heads/main:refs/heads/main`, throwing if the remote rejects any of them
	 */
	push(remote: string, refspecs: string[], options?: PushOptions): void;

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
}
