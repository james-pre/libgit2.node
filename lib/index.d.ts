import type { Feature } from './data.js';

/**
 * The version of the linked libgit2
 */
export declare function version(): string;

/**
 * The optional features libgit2 was compiled with
 */
export declare function features(): Feature[];

export * from './data.js';
export * from './options.js';
export * from './repository.js';
