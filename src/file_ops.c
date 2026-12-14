#include "file_ops.h"
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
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
static int parse_mode(const char *text,
                      mode_t maximum,
                      mode_t *result)
{
    if (text == NULL || *text == '\0') {
        return -1;
    }

    for (const char *p = text; *p != '\0'; p++) {
        if (*p < '0' || *p > '7') {
            return -1;
        }
    }

    errno = 0;

    unsigned long value = strtoul(text, NULL, 8);

    if (errno == ERANGE || value > maximum) {
        return -1;
    }

    *result = (mode_t)value;

    return 0;
}

int mychmod(size_t argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "Usage: mychmod mode file\n");
        return 2;
    }

    mode_t mode;

    if (parse_mode(argv[1], 07777, &mode) == -1) {
        fprintf(stderr, "mychmod: invalid mode: %s\n",
                argv[1]);
        return 2;
    }

    if (chmod(argv[2], mode) == -1) {
        perror("mychmod");
        return 1;
    }

    return 0;
}

int myumask(size_t argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: myumask mask\n");
        return 2;
    }

    mode_t mask;

    if (parse_mode(argv[1], 0777, &mask) == -1) {
        fprintf(stderr, "myumask: invalid mask: %s\n",
                argv[1]);
        return 2;
    }

    char directory[] = "/tmp/myumask_XXXXXX";

    mode_t old_mask = umask(0077);

    if (mkdtemp(directory) == NULL) {
        perror("myumask: mkdtemp");
        umask(old_mask);
        return 1;
    }

    char path[128];

    snprintf(path, sizeof(path), "%s/testfile", directory);

    umask(mask);

    int fd = open(path, O_CREAT | O_EXCL | O_WRONLY, 0666);

    umask(old_mask);

    if (fd == -1) {
        perror("myumask: open");
        rmdir(directory);
        return 1;
    }

    struct stat info;
    int status = 0;

    if (fstat(fd, &info) == -1) {
        perror("myumask: fstat");
        status = 1;
    } else {
        printf("Requested mode: 0666\n");
        printf("Applied umask: %04o\n", (unsigned)mask);
        printf("Resulting mode: %04o\n",
               (unsigned)(info.st_mode & 0777));
    }

    if (close(fd) == -1) {
        perror("myumask: close");
        status = 1;
    }

    if (unlink(path) == -1) {
        perror("myumask: unlink");
        status = 1;
    }

    if (rmdir(directory) == -1) {
        perror("myumask: rmdir");
        status = 1;
    }

    return status;
}

int myunlink(size_t argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: myunlink file\n");
        return 2;
    }

    if (unlink(argv[1]) == -1) {
        perror("myunlink");
        return 1;
    }

    return 0;
}