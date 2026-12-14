#ifndef INODE_TRACKER_H
#define INODE_TRACKER_H

#include <stddef.h>
#include <sys/types.h>
#include <sys/stat.h>

typedef struct InodeNode {
    dev_t device;
    ino_t inode;
    struct InodeNode *next;
} InodeNode;

typedef struct {
    InodeNode **buckets;
    size_t capacity;
    size_t count;
    int track_files;
} InodeTracker;

int inode_tracker_init(InodeTracker *tracker, int track_files);

void inode_tracker_destroy(InodeTracker *tracker);

int inode_tracker_visit(
    const char *path,
    const struct stat *metadata,
    void *context
);

#endif