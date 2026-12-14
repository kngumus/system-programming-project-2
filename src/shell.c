#include "file_ops.h"
#include "shell.h"
#include "redirection.h"
#include "dir_manager.h"
#include "benchmark.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

typedef struct {
    char **argv;
    size_t argc;
    Redirection *redirs;
    size_t redir_count;
} Command;

typedef enum {
    TOKEN_END,
    TOKEN_WORD,
    TOKEN_REDIRECTION
} TokenType;

typedef struct {
    TokenType type;
    char *word;
    Redirection redir;
} Token;

/* Release all memory owned by a parsed command. */
static void free_command(Command *cmd)
{
    for (size_t i = 0; i < cmd->argc; i++) {
        free(cmd->argv[i]);
    }

    for (size_t i = 0; i < cmd->redir_count; i++) {
        free(cmd->redirs[i].path);
    }

    free(cmd->argv);
    free(cmd->redirs);

    memset(cmd, 0, sizeof(*cmd));
}

static int is_operator(char c)
{
    return c != '\0' && strchr("<>|&;", c) != NULL;
}

static int is_delimiter(char c)
{
    return c == '\0' ||
           isspace((unsigned char)c) ||
           is_operator(c);
}

/* Read one argument or redirection operator. */
static int next_token(const char **cursor, Token *token)
{
    memset(token, 0, sizeof(*token));

    const char *p = *cursor;

    while (isspace((unsigned char)*p)) {
        p++;
    }

    if (*p == '\0') {
        token->type = TOKEN_END;
        *cursor = p;
        return 0;
    }

    int target_fd = -1;

    /*
     * Detect explicit output descriptors such as 2>, 3>, 9>.
     * Digits count as descriptors only when directly followed
     * by an unquoted output redirection operator.
     */
    const char *digits = p;

    while (isdigit((unsigned char)*digits)) {
        digits++;
    }

    if (digits != p && *digits == '>') {

        errno = 0;
        long value = strtol(p, NULL, 10);

        if (errno == ERANGE || value > INT_MAX || value < 0) {
            fprintf(stderr, "Syntax error: invalid file descriptor\n");
            return -1;
        }

        target_fd = (int)value;
        p = digits;
    }

    if (*p == '<' || *p == '>') {

        token->type = TOKEN_REDIRECTION;
        token->redir.source_fd = -1;

        if (*p == '<') {

            token->redir.type = REDIR_INPUT;
            token->redir.target_fd = STDIN_FILENO;
            p++;

        } else {

            if (target_fd == -1) {
                target_fd = STDOUT_FILENO;
            }

            token->redir.target_fd = target_fd;
            token->redir.type = REDIR_TRUNCATE;
            p++;

            if (*p == '>') {
                token->redir.type = REDIR_APPEND;
                p++;
            }

            if (*p == '&') {

                /* Support the required 2>&1 duplication. */
                if (target_fd != STDERR_FILENO ||
                    token->redir.type != REDIR_TRUNCATE ||
                    p[1] != '1' ||
                    !is_delimiter(p[2])) {

                    fprintf(stderr,
                            "Syntax error: unsupported descriptor duplication\n");
                    return -1;
                }

                token->redir.type = REDIR_DUP;
                token->redir.source_fd = STDOUT_FILENO;

                p += 2;
            }
        }

        *cursor = p;
        return 0;
    }

    if (is_operator(*p)) {
        fprintf(stderr,
                "Syntax error: unsupported operator '%c'\n",
                *p);
        return -1;
    }

    char *word = malloc(strlen(p) + 1);

    if (word == NULL) {
        perror("malloc");
        return -1;
    }

    char *out = word;
    char quote = '\0';

    while (*p != '\0') {

        if (quote == '\0' && is_delimiter(*p)) {
            break;
        }

        if (quote == '\0' && (*p == '\'' || *p == '"')) {
            quote = *p++;
            continue;
        }

        if (quote != '\0' && *p == quote) {
            quote = '\0';
            p++;
            continue;
        }

        if (*p == '\\' && quote != '\'') {

            if (p[1] == '\0') {
                fprintf(stderr, "Syntax error: incomplete escape\n");
                free(word);
                return -1;
            }

            /*
             * Inside double quotes, preserve backslashes
             * before ordinary characters, including \n.
             */
            if (quote == '"' &&
                strchr("$`\"\\", p[1]) == NULL) {

                *out++ = *p++;
                continue;
            }

            p++;
            *out++ = *p++;
            continue;
        }

        *out++ = *p++;
    }

    if (quote != '\0') {
        fprintf(stderr, "Syntax error: unmatched quote\n");
        free(word);
        return -1;
    }

    *out = '\0';

    token->type = TOKEN_WORD;
    token->word = word;

    *cursor = p;

    return 0;
}

/* Build argv and preserve redirection order separately. */
static int parse_command(const char *line, Command *cmd)
{
    size_t capacity = strlen(line) + 1;

    cmd->argv = calloc(capacity, sizeof(*cmd->argv));
    cmd->redirs = calloc(capacity, sizeof(*cmd->redirs));

    if (cmd->argv == NULL || cmd->redirs == NULL) {
        perror("calloc");
        free_command(cmd);
        return -1;
    }

    const char *cursor = line;

    while (1) {

        Token token;

        if (next_token(&cursor, &token) != 0) {
            free_command(cmd);
            return -1;
        }

        if (token.type == TOKEN_END) {
            break;
        }

        if (token.type == TOKEN_WORD) {
            cmd->argv[cmd->argc++] = token.word;
            continue;
        }

        Redirection redir = token.redir;

        /* All file redirections require a path argument. */
        if (redir.type != REDIR_DUP) {

            Token filename;

            if (next_token(&cursor, &filename) != 0) {
                free_command(cmd);
                return -1;
            }

            if (filename.type != TOKEN_WORD) {
                fprintf(stderr,
                        "Syntax error: missing redirection filename\n");
                free_command(cmd);
                return -1;
            }

            redir.path = filename.word;
        }

        cmd->redirs[cmd->redir_count++] = redir;
    }

    cmd->argv[cmd->argc] = NULL;

    if (cmd->argc == 0 && cmd->redir_count > 0) {
        fprintf(stderr, "Syntax error: missing command\n");
        free_command(cmd);
        return -1;
    }

    return 0;
}

/* Execute a command in a child process. */
static int execute_command(const Command *cmd)
{
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {

        /*
         * Only the child changes its descriptors.
         * The parent shell remains unaffected.
         */
        if (apply_redirections(cmd->redirs,
                               cmd->redir_count) != 0) {
            _exit(1);
        }

        /* Execute custom commands internally. */
        /* Execute custom commands internally. */
        static const struct {
            const char *name;
            int (*handler)(size_t, char **);
        } builtins[] = {
            {"myls",       myls},
            {"mydu",       mydu},
            {"mylink",     mylink},
            {"mysymlink",  mysymlink},
            {"myreadlink", myreadlink},
            {"mychmod",    mychmod},
            {"myumask",    myumask},
            {"myunlink",   myunlink},
            {"mycat_bench", mycat_bench}
        };

        size_t count = sizeof(builtins) / sizeof(builtins[0]);

        for (size_t i = 0; i < count; i++) {
            if (strcmp(cmd->argv[0], builtins[i].name) == 0) {

                int status = builtins[i].handler(
                    cmd->argc,
                    cmd->argv
                );

                if (fflush(stdout) == EOF) {
                    perror("fflush");
                    status = 1;
                }

                _exit(status);
            }
        }
        execvp(cmd->argv[0], cmd->argv);

        int saved_errno = errno;

        perror(cmd->argv[0]);

        _exit(saved_errno == ENOENT ? 127 : 126);
    }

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

int shell_run(void)
{
    char *line = NULL;
    size_t capacity = 0;

    int last_status = 0;
    int interactive = isatty(STDIN_FILENO);

    /* Avoid reading ahead into input intended for a child. */
    setvbuf(stdin, NULL, _IONBF, 0);

    while (1) {

        if (interactive) {
            printf("minishell> ");
            fflush(stdout);
        }

        ssize_t length = getline(&line, &capacity, stdin);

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

        if (length > 0 && line[length - 1] == '\n') {
            line[length - 1] = '\0';
        }

        Command cmd = {0};

        if (parse_command(line, &cmd) != 0) {
            last_status = 2;
            continue;
        }

        if (cmd.argc == 0) {
            free_command(&cmd);
            continue;
        }

        if (strcmp(cmd.argv[0], "exit") == 0) {

            if (cmd.argc != 1 || cmd.redir_count != 0) {
                fprintf(stderr, "Usage: exit\n");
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
