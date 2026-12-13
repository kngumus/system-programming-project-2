#ifndef REDIRECTION_H
#define REDIRECTION_H

#include <stddef.h>

typedef enum {
    REDIR_INPUT,
    REDIR_TRUNCATE,
    REDIR_APPEND,
    REDIR_DUP
} RedirType;

typedef struct {
    RedirType type;
    int target_fd;
    int source_fd;
    char *path;
} Redirection;

int apply_redirections(const Redirection *items, size_t count);

#endif
