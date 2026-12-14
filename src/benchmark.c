#include "benchmark.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <sys/stat.h>

/* Handle partial writes. */
static int write_all(int fd, const char *buffer,
                     size_t length)
{
    size_t total = 0;

    while (total < length) {
        ssize_t written = write(
            fd,
            buffer + total,
            length - total
        );

        if (written == -1) {
            if (errno == EINTR) {
                continue;
            }

            perror("write");
            return -1;
        }

        if (written == 0) {
            fprintf(stderr, "write: no progress\n");
            return -1;
        }

        total += (size_t)written;
    }

    return 0;
}

/* Method A: Byte-level system calls. */
int copy_byte(int source_fd, int target_fd)
{
    char c;

    while (1) {
        ssize_t bytes = read(source_fd, &c, 1);

        if (bytes == 0) {
            break;
        }

        if (bytes == -1) {
            if (errno == EINTR) {
                continue;
            }

            perror("read");
            return -1;
        }

        if (write_all(target_fd, &c, 1) == -1) {
            return -1;
        }
    }

    return 0;
}

/* Method B: Buffered system calls. */
int copy_buffered(int source_fd, int target_fd,
                  size_t buffer_size)
{
    if (buffer_size == 0) {
        fprintf(stderr, "Invalid buffer size\n");
        return -1;
    }

    char *buffer = malloc(buffer_size);

    if (buffer == NULL) {
        perror("malloc");
        return -1;
    }

    int status = 0;

    while (1) {
        ssize_t bytes = read(
            source_fd,
            buffer,
            buffer_size
        );

        if (bytes == 0) {
            break;
        }

        if (bytes == -1) {
            if (errno == EINTR) {
                continue;
            }

            perror("read");
            status = -1;
            break;
        }

        if (write_all(target_fd, buffer,
                      (size_t)bytes) == -1) {
            status = -1;
            break;
        }
    }

    free(buffer);

    return status;
}

/* Method C: Character-level standard I/O. */
int copy_character(FILE *source, FILE *target)
{
    int c;

    while ((c = fgetc(source)) != EOF) {

        if (fputc(c, target) == EOF) {
            perror("fputc");
            return -1;
        }
    }

    if (ferror(source)) {
        perror("fgetc");
        return -1;
    }

    if (fflush(target) == EOF) {
        perror("fflush");
        return -1;
    }

    return 0;
}

/* Method D: Buffered standard I/O. */
int copy_stdio_buffered(FILE *source, FILE *target,
                        size_t buffer_size)
{
    if (buffer_size == 0) {
        fprintf(stderr, "Invalid buffer size\n");
        return -1;
    }

    unsigned char *buffer = malloc(buffer_size);

    if (buffer == NULL) {
        perror("malloc");
        return -1;
    }

    int status = 0;
    size_t bytes_read;

    while ((bytes_read = fread(
                buffer, 1, buffer_size, source)) > 0) {

        size_t bytes_written = fwrite(
            buffer, 1, bytes_read, target
        );

        if (bytes_written != bytes_read) {
            perror("fwrite");
            status = -1;
            break;
        }
    }

    if (ferror(source)) {
        perror("fread");
        status = -1;
    }

    if (fflush(target) == EOF) {
        perror("fflush");
        status = -1;
    }

    free(buffer);

    return status;
}

typedef struct {
    const char *name;
    char method;
    size_t buffer_size;
} BenchmarkConfig;

static const BenchmarkConfig configs[] = {
    {"A",       'A', 1},
    {"B_128",   'B', 128},
    {"B_1024",  'B', 1024},
    {"B_8192",  'B', 8192},
    {"B_65536", 'B', 65536},
    {"C",       'C', 1},
    {"D_128",   'D', 128},
    {"D_1024",  'D', 1024},
    {"D_8192",  'D', 8192},
    {"D_65536", 'D', 65536}
};

static int run_system_copy(
    const char *source,
    const char *target,
    const BenchmarkConfig *config)
{
    int source_fd = open(source, O_RDONLY);

    if (source_fd == -1) {
        perror("open source");
        return -1;
    }

    int target_fd = open(
        target,
        O_WRONLY | O_CREAT | O_EXCL,
        0644
    );

    if (target_fd == -1) {
        perror("open target");
        close(source_fd);
        return -1;
    }

    int status;

    if (config->method == 'A') {
        status = copy_byte(source_fd, target_fd);
    } else {
        status = copy_buffered(
            source_fd,
            target_fd,
            config->buffer_size
        );
    }

    if (close(source_fd) == -1) {
        perror("close source");
        status = -1;
    }

    if (close(target_fd) == -1) {
        perror("close target");
        status = -1;
    }

    return status;
}

static int run_stdio_copy(
    const char *source,
    const char *target,
    const BenchmarkConfig *config)
{
    FILE *input = fopen(source, "rb");

    if (input == NULL) {
        perror("fopen source");
        return -1;
    }

    FILE *output = fopen(target, "wbx");

    if (output == NULL) {
        perror("fopen target");
        fclose(input);
        return -1;
    }

    int status;

    if (config->method == 'C') {
        status = copy_character(input, output);
    } else {
        status = copy_stdio_buffered(
            input,
            output,
            config->buffer_size
        );
    }

    if (fclose(input) == EOF) {
        perror("fclose source");
        status = -1;
    }

    if (fclose(output) == EOF) {
        perror("fclose target");
        status = -1;
    }

    return status;
}

int mycat_bench(size_t argc, char **argv)
{
    if (argc != 3 && argc != 4) {
        fprintf(stderr,
                "Usage: mycat_bench source target [method]\n");
        return 2;
    }

    const char *source = argv[1];
    const char *prefix = argv[2];

    struct stat source_info;

    if (stat(source, &source_info) == -1) {
        perror("mycat_bench: source");
        return 1;
    }

    if (!S_ISREG(source_info.st_mode)) {
        fprintf(stderr,
                "mycat_bench: source must be a regular file\n");
        return 1;
    }

    size_t count = sizeof(configs) / sizeof(configs[0]);

    int matched = 0;
    int status = 0;

    for (size_t i = 0; i < count; i++) {

        const BenchmarkConfig *config = &configs[i];

        if (argc == 4 &&
            strcmp(argv[3], config->name) != 0) {
            continue;
        }

        matched = 1;

        char target[4096];

        int length = snprintf(
            target,
            sizeof(target),
            "%s_%s.bin",
            prefix,
            config->name
        );

        if (length < 0 ||
            (size_t)length >= sizeof(target)) {
            fprintf(stderr, "Target path too long\n");
            return 1;
        }

        struct stat target_info;

        if (lstat(target, &target_info) == 0) {

            if (!S_ISREG(target_info.st_mode)) {
                fprintf(stderr,
                        "Unsafe target: %s\n", target);
                return 1;
            }

            if (source_info.st_dev == target_info.st_dev &&
                source_info.st_ino == target_info.st_ino) {

                fprintf(stderr,
                        "Source and target are the same file\n");
                return 1;
            }

            if (unlink(target) == -1) {
                perror("unlink old target");
                return 1;
            }

        } else if (errno != ENOENT) {
            perror("lstat target");
            return 1;
        }

        int result;

        if (config->method == 'A' ||
            config->method == 'B') {

            result = run_system_copy(
                source, target, config
            );

        } else {

            result = run_stdio_copy(
                source, target, config
            );
        }

        if (result == 0) {
            printf("[OK] %s -> %s\n",
                   config->name, target);
        } else {
            fprintf(stderr, "[FAIL] %s\n",
                    config->name);
            status = 1;
        }
    }

    if (!matched) {
        fprintf(stderr,
                "mycat_bench: unknown method\n");
        return 2;
    }

    return status;
}