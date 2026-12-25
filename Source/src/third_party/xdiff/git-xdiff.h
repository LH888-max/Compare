/*
 * Standalone C portability shim for LibXDiff (sourced from libgit2 deps/xdiff).
 * Licensed under GNU LGPL v2.1 (see LICENSE in this directory).
 */
#ifndef INCLUDE_git_xdiff_h__
#define INCLUDE_git_xdiff_h__

#include <ctype.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if !defined(__STDC_VERSION__) || (__STDC_VERSION__ < 199901L)
# if defined(_MSC_VER)
#  ifndef inline
#   define inline __inline
#  endif
# elif defined(__GNUC__)
#  ifndef inline
#   define inline __inline__
#  endif
# else
#  ifndef inline
#   define inline
#  endif
# endif
#endif

#if defined(_MSC_VER)
# define XDL_UNUSED
#elif defined(__GNUC__) || defined(__clang__)
# define XDL_UNUSED __attribute__((unused))
#else
# define XDL_UNUSED
#endif

static inline void *xdl_safe_malloc(size_t n) {
    return malloc(n ? n : 1);
}

static inline void *xdl_safe_calloc(size_t n, size_t sz) {
    return calloc(n ? n : 1, sz ? sz : 1);
}

#define xdl_malloc(x) xdl_safe_malloc(x)
#define xdl_calloc(n, sz) xdl_safe_calloc((n), (sz))
#define xdl_free(ptr) free(ptr)
#define xdl_realloc(ptr, x) realloc((ptr), (x) ? (x) : 1)

#define XDL_BUG(msg) do { (void)(msg); abort(); } while (0)

typedef struct xdl_regex_stub {
    int unused;
} xdl_regex_t;

typedef struct xdl_regmatch_stub {
    size_t rm_so;
    size_t rm_eo;
} xdl_regmatch_t;

static inline int xdl_regexec_buf(
    const xdl_regex_t *preg, const char *buf, size_t size,
    size_t nmatch, xdl_regmatch_t pmatch[], int eflags)
{
    (void)preg;
    (void)buf;
    (void)size;
    (void)nmatch;
    (void)pmatch;
    (void)eflags;
    return -1;
}

#endif
