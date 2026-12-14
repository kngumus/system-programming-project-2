#include "file_ops.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdint.h>

int mylink(size_t argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "Usage: mylink source target\n");
        return 2;
    }

    if (link(argv[1], argv[2]) == -1) {
        perror("mylink");
        return 1;
    }

    return 0;
}

int mysymlink(size_t argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr,
                "Usage: mysymlink target link_name\n");
        return 2;
    }

    if (symlink(argv[1], argv[2]) == -1) {
        perror("mysymlink");
        return 1;
    }

    return 0;
}

int myreadlink(size_t argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: myreadlink link_name\n");
        return 2;
    }

    size_t capacity = 256;

    while (1) {
        char *buffer = malloc(capacity + 1);

        if (buffer == NULL) {
            perror("myreadlink: malloc");
            return 1;
        }

        ssize_t length = readlink(
            argv[1], buffer, capacity
        );

        if (length == -1) {
            perror("myreadlink");
            free(buffer);
            return 1;
        }

        if ((size_t)length < capacity) {
            buffer[length] = '\0';
            printf("%s\n", buffer);
            free(buffer);
            return 0;
        }

        free(buffer);

        if (capacity > (SIZE_MAX - 1) / 2) {
            fprintf(stderr, "myreadlink: target too long\n");
            return 1;
        }

        capacity *= 2;
    }
}