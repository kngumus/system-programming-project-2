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
