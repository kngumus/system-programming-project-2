#include "redirection.h"

#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>

/* Apply redirections in their original left-to-right order. */
int apply_redirections(const Redirection *items, size_t count)
{
    for (size_t i = 0; i < count; i++) {

        const Redirection *r = &items[i];

        /* Descriptor duplication, such as 2>&1. */
        if (r->type == REDIR_DUP) {

            if (dup2(r->source_fd, r->target_fd) == -1) {
                perror("dup2");
                return -1;
            }

            continue;
        }

        int flags;

        switch (r->type) {

            case REDIR_INPUT:
                flags = O_RDONLY;
                break;

            case REDIR_TRUNCATE:
                flags = O_WRONLY | O_CREAT | O_TRUNC;
                break;

            case REDIR_APPEND:
                flags = O_WRONLY | O_CREAT | O_APPEND;
                break;

            default:
                fprintf(stderr, "Invalid redirection type\n");
                return -1;
        }

        int fd = open(r->path, flags, 0666);

        if (fd == -1) {
            perror(r->path);
            return -1;
        }

        /*
         * open() may return the requested target descriptor
         * if that descriptor is currently unused.
         */
        if (fd != r->target_fd) {

            if (dup2(fd, r->target_fd) == -1) {
                perror("dup2");
                close(fd);
                return -1;
            }

            if (close(fd) == -1) {
                perror("close");
                return -1;
            }
        }
    }

    return 0;
}
