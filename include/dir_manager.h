#ifndef DIR_MANAGER_H
#define DIR_MANAGER_H

#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>

typedef struct {
    uintmax_t logical_bytes;
    uintmax_t files;
    uintmax_t directories;
    uintmax_t errors;
} WalkStats;

/*
 * Optional visitor for regular files and directories.
 *
 * Return  0: accept the entry.
 * Return  1: skip the entry.
 * Return -1: abort traversal due to an error.
 *
 * Reserved for inode tracking integration.
 */
typedef int (*EntryVisitor)(
    const char *path,
    const struct stat *metadata,
    void *context
);

int myls(size_t argc, char **argv);
int mydu(size_t argc, char **argv);

int walk_directory(
    const char *root,
    WalkStats *stats,
    EntryVisitor visitor,
    void *context
);

#endif
