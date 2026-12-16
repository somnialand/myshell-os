#include "shell.h"

int is_builtin(const char *cmd) {
    if (!cmd) return 0;
    return (strcmp(cmd, "cd") == 0 ||
            strcmp(cmd, "pwd") == 0 ||
            strcmp(cmd, "echo") == 0 ||
            strcmp(cmd, "exit") == 0);
}

static void print_escaped(const char *s, int *suppress_newline) {
    for (int i = 0; s[i] != '\0'; i++) {
        if (s[i] == '\\' && s[i + 1] != '\0') {
            i++;
            switch (s[i]) {
                case 'a': putchar('\a'); break;
                case 'b': putchar('\b'); break;
                case 'c': *suppress_newline = 1; return;
                case 'f': putchar('\f'); break;
                case 'n': putchar('\n'); break;
                case 'r': putchar('\r'); break;
                case 't': putchar('\t'); break;
                case 'v': putchar('\v'); break;
                case '\\': putchar('\\'); break;
                default: putchar('\\'); putchar(s[i]); break;
            }
        } else {
            putchar(s[i]);
        }
    }
}

int run_builtin(Command *cmd) {
    if (strcmp(cmd->argv[0], "cd") == 0) {
        const char *target = (cmd->argc > 1) ? cmd->argv[1] : getenv("HOME");
        if (!target) {
            fprintf(stderr, "cd: HOME not set\n");
            return 1;
        }
        if (chdir(target) < 0) {
            perror("cd");
            return 1;
        }
        return 0;
    }

    if (strcmp(cmd->argv[0], "pwd") == 0) {
        char cwd[MAX_LINE];
        if (getcwd(cwd, sizeof(cwd)) != NULL) {
            printf("%s\n", cwd);
            return 0;
        }
        perror("pwd");
        return 1;
    }

    if (strcmp(cmd->argv[0], "echo") == 0) {
        int no_newline = 0;
        int enable_escape = 0;
        int idx = 1;

        while (idx < cmd->argc && cmd->argv[idx][0] == '-' && cmd->argv[idx][1] != '\0') {
            int valid_flag = 1;
            for (int j = 1; cmd->argv[idx][j] != '\0'; j++) {
                if (cmd->argv[idx][j] != 'n' && cmd->argv[idx][j] != 'e') {
                    valid_flag = 0;
                    break;
                }
            }
            if (!valid_flag) break;
            for (int j = 1; cmd->argv[idx][j] != '\0'; j++) {
                if (cmd->argv[idx][j] == 'n') no_newline = 1;
                if (cmd->argv[idx][j] == 'e') enable_escape = 1;
            }
            idx++;
        }

        for (int i = idx; i < cmd->argc; i++) {
            if (i > idx) putchar(' ');
            if (enable_escape) {
                print_escaped(cmd->argv[i], &no_newline);
            } else {
                fputs(cmd->argv[i], stdout);
            }
        }
        if (!no_newline) putchar('\n');
        fflush(stdout);
        return 0;
    }

    if (strcmp(cmd->argv[0], "exit") == 0) {
        int code = (cmd->argc > 1) ? atoi(cmd->argv[1]) : 0;
        exit(code);
    }

    return 1;
}
