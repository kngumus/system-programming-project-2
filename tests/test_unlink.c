#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>

int main(void)
{
    char directory[] = "/tmp/unlink_demo_XXXXXX";
    char path[128];
    char buffer[128] = {0};

    const char *message = "System Programming Project 2";

    if (mkdtemp(directory) == NULL) {
        perror("mkdtemp");
        return 1;
    }

    snprintf(path, sizeof(path), "%s/test.txt", directory);

    int fd = open(path, O_CREAT | O_EXCL | O_RDWR, 0600);

    if (fd == -1) {
        perror("open");
        rmdir(directory);
        return 1;
    }

    int status = 1;

    printf("[PASS] File opened with fd = %d\n", fd);

    if (write(fd, message, strlen(message))
        != (ssize_t)strlen(message)) {
        fprintf(stderr, "Write failed\n");
        goto cleanup;
    }

    printf("[PASS] Data written successfully\n");

    if (unlink(path) == -1) {
        perror("unlink");
        goto cleanup;
    }

    printf("[PASS] File name removed\n");

    if (access(path, F_OK) != -1 || errno != ENOENT) {
        fprintf(stderr, "File name removal not verified\n");
        goto cleanup;
    }

    printf("[PASS] File name no longer exists\n");

    struct stat info;

    if (fstat(fd, &info) == -1) {
        perror("fstat");
        goto cleanup;
    }

    if (info.st_nlink != 0) {
        fprintf(stderr, "Unexpected link count\n");
        goto cleanup;
    }

    printf("[PASS] Link count is zero\n");

    if (lseek(fd, 0, SEEK_SET) == -1) {
        perror("lseek");
        goto cleanup;
    }

    ssize_t bytes = read(fd, buffer, sizeof(buffer) - 1);

    if (bytes == -1) {
        perror("read");
        goto cleanup;
    }

    buffer[bytes] = '\0';

    if (strcmp(buffer, message) != 0) {
        fprintf(stderr, "Content mismatch\n");
        goto cleanup;
    }

    printf("[PASS] Data readable after unlink\n");
    printf("Content: %s\n", buffer);

    status = 0;

cleanup:
    if (close(fd) == -1) {
        perror("close");
        status = 1;
    } else {
        printf("[PASS] File descriptor closed\n");
    }

    if (status != 0) {
        unlink(path);
    }

    if (rmdir(directory) == -1) {
        perror("rmdir");
        status = 1;
    }

    if (status == 0) {
        printf("\nUnlink demonstration PASSED\n");
    }

    return status;
}