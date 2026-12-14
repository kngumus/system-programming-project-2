#include "inode_tracker.h"

#include <stdint.h>
#include <stdlib.h>

#define INITIAL_CAPACITY 128

static size_t hash_inode(dev_t device, ino_t inode,
                         size_t capacity)
{
    uintmax_t key = (uintmax_t)device * 31u
                  + (uintmax_t)inode;

    return (size_t)(key % capacity);
}

int inode_tracker_init(InodeTracker *tracker, int track_files)
{
    tracker->capacity = INITIAL_CAPACITY;
    tracker->count = 0;
    tracker->track_files = track_files;

    tracker->buckets = calloc(
        tracker->capacity,
        sizeof(InodeNode *)
    );

    if (tracker->buckets == NULL) {
        return -1;
    }

    return 0;
}

void inode_tracker_destroy(InodeTracker *tracker)
{
    if (tracker == NULL || tracker->buckets == NULL) {
        return;
    }

    for (size_t i = 0; i < tracker->capacity; i++) {
        InodeNode *current = tracker->buckets[i];

        while (current != NULL) {
            InodeNode *next = current->next;

            free(current);
            current = next;
        }
    }

    free(tracker->buckets);

    tracker->buckets = NULL;
    tracker->capacity = 0;
    tracker->count = 0;
}

static int resize_tracker(InodeTracker *tracker)
{
    if (tracker->capacity > SIZE_MAX / 2) {
        return -1;
    }

    size_t new_capacity = tracker->capacity * 2;

    InodeNode **new_buckets = calloc(
        new_capacity,
        sizeof(InodeNode *)
    );

    if (new_buckets == NULL) {
        return -1;
    }

    for (size_t i = 0; i < tracker->capacity; i++) {
        InodeNode *current = tracker->buckets[i];

        while (current != NULL) {
            InodeNode *next = current->next;

            size_t index = hash_inode(
                current->device,
                current->inode,
                new_capacity
            );

            current->next = new_buckets[index];
            new_buckets[index] = current;

            current = next;
        }
    }

    free(tracker->buckets);

    tracker->buckets = new_buckets;
    tracker->capacity = new_capacity;

    return 0;
}

int inode_tracker_visit(
    const char *path,
    const struct stat *metadata,
    void *context
)
{
    (void)path;

    InodeTracker *tracker = context;

    if (S_ISREG(metadata->st_mode) &&
        !tracker->track_files) {
        return 0;
    }

    if (!S_ISREG(metadata->st_mode) &&
        !S_ISDIR(metadata->st_mode)) {
        return 0;
    }

    dev_t device = metadata->st_dev;
    ino_t inode = metadata->st_ino;

    size_t index = hash_inode(
        device,
        inode,
        tracker->capacity
    );

    InodeNode *current = tracker->buckets[index];

    while (current != NULL) {
        if (current->device == device &&
            current->inode == inode) {
            return 1;
        }

        current = current->next;
    }

    if (tracker->count >= tracker->capacity) {
        if (resize_tracker(tracker) == -1) {
            return -1;
        }

        index = hash_inode(
            device,
            inode,
            tracker->capacity
        );
    }

    InodeNode *node = malloc(sizeof(InodeNode));

    if (node == NULL) {
        return -1;
    }

    node->device = device;
    node->inode = inode;

    node->next = tracker->buckets[index];
    tracker->buckets[index] = node;

    tracker->count++;

    return 0;
}