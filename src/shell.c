#include "shell.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

typedef struct {
    char **argv;
    char *storage;
    size_t argc;
} Command;

/* Release memory allocated during command parsing. */
static void free_command(Command *cmd)
{
    free(cmd->argv);
    free(cmd->storage);

    cmd->argv = NULL;
    cmd->storage = NULL;
    cmd->argc = 0;
}

/* Convert the input line into a NULL-terminated argv array. */
static int parse_command(const char *line, Command *cmd)
{
    size_t length = strlen(line);

    cmd->argc = 0;
    cmd->argv = calloc(length + 2, sizeof(char *));
    cmd->storage = malloc(length + 1);

    if (cmd->argv == NULL || cmd->storage == NULL) {
        perror("memory allocation");
        free_command(cmd);
        return -1;
    }

    const char *p = line;
    char *out = cmd->storage;

    while (*p != '\0') {

        /* Ignore whitespace between arguments. */
        while (isspace((unsigned char)*p)) {
            p++;
        }

        if (*p == '\0') {
            break;
        }

        cmd->argv[cmd->argc++] = out;

        char quote = '\0';

        while (*p != '\0') {

            if (quote == '\0' &&
                isspace((unsigned char)*p)) {
                break;
            }

            /* Open a quoted section. */
            if (quote == '\0' &&
                (*p == '\'' || *p == '"')) {
                quote = *p++;
                continue;
            }

            /* Close a quoted section. */
            if (quote != '\0' && *p == quote) {
                quote = '\0';
                p++;
                continue;
            }

            /* Handle escaped characters outside single quotes. */
            if (*p == '\\' && quote != '\'') {

                if (*(p + 1) == '\0') {
                    fprintf(stderr,
                            "Syntax error: incomplete escape\n");
                    free_command(cmd);
                    return -1;
                }

                p++;
                *out++ = *p++;
                continue;
            }

            /* Operators will be handled in the next phase. */
            if (quote == '\0' &&
                strchr("<>|&;", *p) != NULL) {
                fprintf(stderr,
                        "Syntax error: unsupported operator '%c'\n",
                        *p);
                free_command(cmd);
                return -1;
            }

            *out++ = *p++;
        }

        if (quote != '\0') {
            fprintf(stderr,
                    "Syntax error: unmatched quote\n");
            free_command(cmd);
            return -1;
        }

        *out++ = '\0';
    }

    cmd->argv[cmd->argc] = NULL;

    return 0;
}

/* Execute an external command in a separate child process. */
static int execute_command(const Command *cmd)
{
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        /* Child process. */
        execvp(cmd->argv[0], cmd->argv);

        /* Reached only when execvp() fails. */
        int saved_errno = errno;

        perror(cmd->argv[0]);

        _exit(saved_errno == ENOENT ? 127 : 126);
    }

    /* Parent process waits for the child. */
    int status;
    pid_t result;

    do {
        result = waitpid(pid, &status, 0);
    } while (result == -1 && errno == EINTR);

    if (result == -1) {
        perror("waitpid");
        return 1;
    }

    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }

    if (WIFSIGNALED(status)) {
        fprintf(stderr,
                "Child terminated by signal %d\n",
                WTERMSIG(status));

        return 128 + WTERMSIG(status);
    }

    return 1;
}

/* Main interactive shell loop. */
int shell_run(void)
{
    char *line = NULL;
    size_t capacity = 0;

    int last_status = 0;
    int interactive = isatty(STDIN_FILENO);

    while (1) {

        if (interactive) {
            printf("minishell> ");
            fflush(stdout);
        }

        ssize_t length = getline(&line,
                                 &capacity,
                                 stdin);

        if (length == -1) {

            if (feof(stdin)) {
                if (interactive) {
                    putchar('\n');
                }
                break;
            }

            perror("getline");
            last_status = 1;
            break;
        }

        /* Remove the newline returned by getline(). */
        if (length > 0 && line[length - 1] == '\n') {
            line[length - 1] = '\0';
        }

        Command cmd = {0};

        if (parse_command(line, &cmd) != 0) {
            last_status = 2;
            continue;
        }

        /* Ignore empty input. */
        if (cmd.argc == 0) {
            free_command(&cmd);
            continue;
        }

        /* Built-in command: exit. */
        if (strcmp(cmd.argv[0], "exit") == 0) {

            if (cmd.argc != 1) {
                fprintf(stderr,
                        "Usage: exit\n");

                free_command(&cmd);
                last_status = 2;
                continue;
            }

            free_command(&cmd);
            break;
        }

        last_status = execute_command(&cmd);

        free_command(&cmd);
    }

    free(line);

    return last_status;
}
