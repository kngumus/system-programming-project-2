#include "inode_tracker.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    InodeTracker tracker;
    struct stat metadata;

    memset(&metadata, 0, sizeof(metadata));

    assert(inode_tracker_init(&tracker, 1) == 0);

    metadata.st_dev = 1;
    metadata.st_ino = 100;
    metadata.st_mode = 0100644;

    // Test 1: First visit
    assert(inode_tracker_visit(
        "a.txt", &metadata, &tracker) == 0);
    printf("[PASS] First inode accepted\n");

    // Test 2: Duplicate inode
    assert(inode_tracker_visit(
        "c.txt", &metadata, &tracker) == 1);
    printf("[PASS] Duplicate inode skipped\n");

    // Test 3: Same inode on another device
    metadata.st_dev = 2;

    assert(inode_tracker_visit(
        "b.txt", &metadata, &tracker) == 0);
    printf("[PASS] Different device accepted\n");

    // Test 4: Repeated directory
    metadata.st_mode = 0040755;
    metadata.st_ino = 200;

    assert(inode_tracker_visit(
        "directory", &metadata, &tracker) == 0);

    assert(inode_tracker_visit(
        "directory", &metadata, &tracker) == 1);
    printf("[PASS] Repeated directory skipped\n");

    // Test 5: Dynamic resizing
    metadata.st_mode = 0100644;

    for (int i = 1000; i < 2000; i++) {
        metadata.st_ino = (ino_t)i;

        assert(inode_tracker_visit(
            "test", &metadata, &tracker) == 0);
    }

    assert(tracker.count == 1003);
    assert(tracker.capacity >= 1003);

    metadata.st_ino = 1000;

    assert(inode_tracker_visit(
        "test", &metadata, &tracker) == 1);

    printf("[PASS] Hash table resizing\n");

    inode_tracker_destroy(&tracker);

    // Test 6: Disabled hard-link tracking
    assert(inode_tracker_init(&tracker, 0) == 0);

    metadata.st_mode = 0100644;
    metadata.st_ino = 300;

    assert(inode_tracker_visit(
        "a.txt", &metadata, &tracker) == 0);

    assert(inode_tracker_visit(
        "c.txt", &metadata, &tracker) == 0);

    printf("[PASS] Disabled hard-link tracking\n");

    // Test 7: Directory tracking in -n mode
    metadata.st_mode = 0040755;

    assert(inode_tracker_visit(
        "dir", &metadata, &tracker) == 0);

    assert(inode_tracker_visit(
        "dir", &metadata, &tracker) == 1);

    printf("[PASS] Directory tracking in -n mode\n");

    inode_tracker_destroy(&tracker);

    printf("\nAll 7 inode tracker tests passed.\n");

    return 0;
}