#pragma once

#include <git2.h>
#include <napi.h>

using namespace Napi;

/** Throws the last libgit2 error as a JS `Error` when `result` is negative. */
void check(const Env &env, int result);
