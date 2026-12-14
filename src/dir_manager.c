#include "inode_tracker.h"
#include "dir_manager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>

typedef struct {
    char *name;
    char suffix;
} DirectoryEntry;

/* Construct a complete path without a fixed-size buffer. */
static char *join_path(const char *directory, const char *name)
{
    size_t dir_len = strlen(directory);
    size_t name_len = strlen(name);

    int separator = dir_len > 0 &&
                    directory[dir_len - 1] != '/';

    if (dir_len > SIZE_MAX - name_len - 2) {
        errno = ENOMEM;
        return NULL;
    }

    size_t length = dir_len + name_len + separator + 1;

    char *path = malloc(length);

    if (path == NULL) {
        return NULL;
    }

    snprintf(path, length, "%s%s%s",
             directory, separator ? "/" : "", name);

    return path;
}

/* Determine the classification suffix using file metadata. */
static char classify_file(const struct stat *metadata)
{
    if (S_ISLNK(metadata->st_mode)) {
        return '@';
    }

    if (S_ISDIR(metadata->st_mode)) {
        return '/';
    }

    if (S_ISREG(metadata->st_mode) &&
        (metadata->st_mode &
         (S_IXUSR | S_IXGRP | S_IXOTH))) {
        return '*';
    }

    return '\0';
}

/* Compare names alphabetically using bytewise ordering. */
static int compare_entries(const void *a, const void *b)
{
    const DirectoryEntry *first = a;
    const DirectoryEntry *second = b;

    return strcmp(first->name, second->name);
}

/* Release every copied filename and the entry array. */
static void free_entries(DirectoryEntry *entries, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        free(entries[i].name);
    }

    free(entries);
}

/* Implement the built-in myls -F command. */
int myls(size_t argc, char **argv)
{
    if ((argc != 2 && argc != 3) ||
        strcmp(argv[1], "-F") != 0) {

        fprintf(stderr, "Usage: myls -F [directory]\n");
        return 2;
    }

    const char *directory = argc == 3 ? argv[2] : ".";

    DIR *stream = opendir(directory);

    if (stream == NULL) {
        perror(directory);
        return 1;
    }

    DirectoryEntry *entries = NULL;

    size_t count = 0;
    size_t capacity = 0;

    int status = 0;

    while (1) {

        /*
         * Reset errno to distinguish end-of-directory
         * from a readdir() failure.
         */
        errno = 0;

        struct dirent *entry = readdir(stream);

        if (entry == NULL) {

            if (errno != 0) {
                perror(directory);
                status = 1;
            }

            break;
        }

        /*
         * Match ordinary ls behaviour:
         * do not display hidden entries.
         */
        if (entry->d_name[0] == '.') {
            continue;
        }

        char *path = join_path(directory, entry->d_name);

        if (path == NULL) {
            perror("myls: join_path");
            status = 1;
            break;
        }

        struct stat metadata;

        /*
         * lstat() examines the symbolic link itself
         * instead of following its target.
         */
        if (lstat(path, &metadata) == -1) {

            perror(path);
            free(path);

            status = 1;
            continue;
        }

        free(path);

        /* Expand the entry array when necessary. */
        if (count == capacity) {

            if (capacity >
                SIZE_MAX / sizeof(*entries) / 2) {

                fprintf(stderr, "myls: too many entries\n");
                status = 1;
                break;
            }

            size_t new_capacity =
                capacity == 0 ? 16 : capacity * 2;

            DirectoryEntry *new_entries =
                realloc(entries,
                        new_capacity * sizeof(*entries));

            if (new_entries == NULL) {
                perror("myls: realloc");
                status = 1;
                break;
            }

            entries = new_entries;
            capacity = new_capacity;
        }

        /*
         * readdir() may reuse its internal storage.
         * Therefore, copy each name before the next call.
         */
        entries[count].name = strdup(entry->d_name);

        if (entries[count].name == NULL) {
            perror("myls: strdup");
            status = 1;
            break;
        }

        entries[count].suffix = classify_file(&metadata);

        count++;
    }

    /* Close the directory before sorting and displaying. */
    if (closedir(stream) == -1) {
        perror(directory);
        status = 1;
    }

    if (count > 1) {
        qsort(entries, count,
              sizeof(*entries), compare_entries);
    }

    /* Display one classified filename per line. */
    for (size_t i = 0; i < count; i++) {

        int result;

        if (entries[i].suffix != '\0') {
            result = printf("%s%c\n",
                            entries[i].name,
                            entries[i].suffix);
        } else {
            result = printf("%s\n", entries[i].name);
        }

        if (result < 0) {
            perror("myls: output");
            status = 1;
            break;
        }
    }

    free_entries(entries, count);

    return status;
}

/* =========================================================
 * Recursive directory analysis using an explicit path stack.
 * ========================================================= */

#include <inttypes.h>

typedef struct DirectoryNode {
    char *path;
    struct stat metadata;
    struct DirectoryNode *next;
} DirectoryNode;

/* Add a directory to the stack. Ownership transfers on success. */
static int push_directory(
    DirectoryNode **stack,
    char *path,
    const struct stat *metadata)
{
    DirectoryNode *node = malloc(sizeof(*node));

    if (node == NULL) {
        return -1;
    }

    node->path = path;
    node->metadata = *metadata;
    node->next = *stack;

    *stack = node;

    return 0;
}

/* Remove the next directory from the stack. */
static DirectoryNode *pop_directory(DirectoryNode **stack)
{
    DirectoryNode *node = *stack;

    if (node != NULL) {
        *stack = node->next;
        node->next = NULL;
    }

    return node;
}

/* Release any remaining directories after traversal. */
static void free_directory_stack(DirectoryNode **stack)
{
    DirectoryNode *node;

    while ((node = pop_directory(stack)) != NULL) {
        free(node->path);
        free(node);
    }
}

/* Record and report a failed filesystem operation. */
static void walk_error(WalkStats *stats, const char *path)
{
    perror(path);
    stats->errors++;
}

/* Call the optional inode-tracking visitor. */
static int visit_entry(
    const char *path,
    const struct stat *metadata,
    WalkStats *stats,
    EntryVisitor visitor,
    void *context)
{
    if (visitor == NULL) {
        return 0;
    }

    int result = visitor(path, metadata, context);

    if (result < 0) {
        fprintf(stderr, "mydu: visitor failed: %s\n", path);
        stats->errors++;
        return -1;
    }

    return result;
}

/* Count an accepted regular file using its logical size. */
static int count_regular_file(
    const char *path,
    const struct stat *metadata,
    WalkStats *stats,
    EntryVisitor visitor,
    void *context)
{
    int decision = visit_entry(
        path, metadata, stats, visitor, context);

    if (decision < 0) {
        return -1;
    }

    if (decision > 0) {
        return 0;
    }

    if (metadata->st_size < 0 ||
        (uintmax_t)metadata->st_size >
        UINTMAX_MAX - stats->logical_bytes) {

        fprintf(stderr, "mydu: size overflow: %s\n", path);

        stats->errors++;

        return -1;
    }

    stats->logical_bytes += (uintmax_t)metadata->st_size;
    stats->files++;

    return 0;
}

/*
 * Walk the directory tree without following symbolic links.
 *
 * At most one DIR stream is open at a time.
 *
 * A NULL visitor counts every regular directory entry,
 * including multiple hard links to the same inode.
 */
int walk_directory(
    const char *root,
    WalkStats *stats,
    EntryVisitor visitor,
    void *context)
{
    memset(stats, 0, sizeof(*stats));

    DirectoryNode *stack = NULL;

    char *root_path = strdup(root);

    if (root_path == NULL) {
        walk_error(stats, "mydu: strdup");
        return 1;
    }

    /*
     * Remove trailing slashes so lstat() examines a final
     * symbolic link itself, rather than following it.
     */
    size_t length = strlen(root_path);

    while (length > 1 && root_path[length - 1] == '/') {
        root_path[--length] = '\0';
    }

    struct stat root_metadata;

    if (lstat(root_path, &root_metadata) == -1) {
        walk_error(stats, root_path);
        free(root_path);
        return 1;
    }

    if (!S_ISDIR(root_metadata.st_mode)) {
        errno = ENOTDIR;
        walk_error(stats, root_path);
        free(root_path);
        return 1;
    }

    if (push_directory(&stack, root_path,
                       &root_metadata) == -1) {

        walk_error(stats, "mydu: malloc");
        free(root_path);
        return 1;
    }

    int fatal_error = 0;

    while (stack != NULL && !fatal_error) {

        DirectoryNode *node = pop_directory(&stack);

        /*
         * The future inode tracker can prevent repeated
         * directory visits before opendir() is called.
         */
        int decision = visit_entry(
            node->path,
            &node->metadata,
            stats,
            visitor,
            context
        );

        if (decision != 0) {

            if (decision < 0) {
                fatal_error = 1;
            }

            free(node->path);
            free(node);
            continue;
        }

        DIR *stream = opendir(node->path);

        if (stream == NULL) {
            walk_error(stats, node->path);
            free(node->path);
            free(node);
            continue;
        }

        stats->directories++;

        while (1) {

            errno = 0;

            struct dirent *entry = readdir(stream);

            if (entry == NULL) {

                if (errno != 0) {
                    walk_error(stats, node->path);
                }

                break;
            }

            /* Skip the current and parent directory entries. */
            if (strcmp(entry->d_name, ".") == 0 ||
                strcmp(entry->d_name, "..") == 0) {
                continue;
            }

            char *path = join_path(
                node->path, entry->d_name);

            if (path == NULL) {
                walk_error(stats, "mydu: join_path");
                fatal_error = 1;
                break;
            }

            struct stat metadata;

            if (lstat(path, &metadata) == -1) {
                walk_error(stats, path);
                free(path);
                continue;
            }

            /* Do not count or follow symbolic links. */
            if (S_ISLNK(metadata.st_mode)) {
                free(path);
                continue;
            }

            if (S_ISDIR(metadata.st_mode)) {

                /*
                 * Queue the directory for later processing.
                 * Do not open it while this stream is active.
                 */
                if (push_directory(
                        &stack, path, &metadata) == -1) {

                    walk_error(stats, "mydu: malloc");
                    free(path);
                    fatal_error = 1;
                    break;
                }

                /* The stack now owns path. */
                continue;
            }

            if (S_ISREG(metadata.st_mode)) {

                if (count_regular_file(
                        path,
                        &metadata,
                        stats,
                        visitor,
                        context) == -1) {

                    fatal_error = 1;
                    free(path);
                    break;
                }
            }

            /* Ignore other file types, such as FIFOs. */
            free(path);
        }

        /*
         * Close the current stream before opening
         * another directory from the stack.
         */
        if (closedir(stream) == -1) {
            walk_error(stats, node->path);
            fatal_error = 1;
        }

        free(node->path);
        free(node);
    }

    free_directory_stack(&stack);

    return stats->errors == 0 ? 0 : 1;
}

/* Display logical size in bytes and a human-readable unit. */
static void print_walk_stats(const WalkStats *stats)
{
    printf("Total logical size: %" PRIuMAX " bytes",
           stats->logical_bytes);

    if (stats->logical_bytes >= 1048576) {

        printf(" (%.2f MiB)\n",
               (double)stats->logical_bytes / 1048576.0);

    } else {

        printf(" (%.2f KiB)\n",
               (double)stats->logical_bytes / 1024.0);
    }

    printf("Regular files: %" PRIuMAX "\n", stats->files);
    printf("Directories: %" PRIuMAX "\n", stats->directories);
    printf("Errors: %" PRIuMAX "\n", stats->errors);
}

/* Directory size analysis with optional hard-link tracking. */
int mydu(size_t argc, char **argv)
{
    if (argc > 3 ||
        (argc == 3 && strcmp(argv[1], "-n") != 0) ||
        (argc >= 2 && argv[1][0] == '-' &&
         strcmp(argv[1], "-n") != 0)) {

        fprintf(stderr, "Usage: mydu [-n] [directory]\n");
        return 2;
    }

    int track_files = !(argc >= 2 &&
                        strcmp(argv[1], "-n") == 0);

    const char *directory = ".";

    if (track_files && argc == 2) {
        directory = argv[1];
    } else if (!track_files && argc == 3) {
        directory = argv[2];
    }

    InodeTracker tracker;

    if (inode_tracker_init(&tracker, track_files) == -1) {
        perror("mydu: inode tracker initialization");
        return 1;
    }

    WalkStats stats = {0};

    int status = walk_directory(
        directory,
        &stats,
        inode_tracker_visit,
        &tracker
    );

    inode_tracker_destroy(&tracker);

    printf("Mode: inode tracking %s\n",
           track_files ? "enabled" : "disabled");

    print_walk_stats(&stats);

    if (status != 0) {
        fprintf(stderr,
                "mydu: traversal incomplete; totals may be partial\n");
    }

    return status;
}
