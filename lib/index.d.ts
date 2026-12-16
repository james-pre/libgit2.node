export type Feature = 'threads' | 'https' | 'ssh' | 'nsec';

/**
 * The version of the linked libgit2
 */
export declare function version(): string;

/**
 * The optional features libgit2 was compiled with
 */
export declare function features(): Feature[];
