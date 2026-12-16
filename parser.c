#include "shell.h"

/* Bước 1: Thực thi lệnh trong cặp dấu huyền `...` và thay thế bằng stdout của nó */
char *expand_backticks(const char *input) {
    size_t cap = MAX_LINE;
    size_t len = 0;
    char *result = malloc(cap);
    if (!result) return NULL;
    result[0] = '\0';

    int in_sq = 0;
    for (size_t i = 0; input[i] != '\0'; i++) {
        if (input[i] == '\'') {
            in_sq = !in_sq;
        }

        if (input[i] == '`' && !in_sq) {
            size_t start = i + 1;
            size_t end = start;
            while (input[end] != '\0' && input[end] != '`') {
                end++;
            }
            if (input[end] == '\0') {
                fprintf(stderr, "Syntax error: unclosed backtick `\n");
                free(result);
                return NULL;
            }

            char *subcmd = strndup(input + start, end - start);
            int pfd[2];
            if (pipe(pfd) < 0) {
                perror("pipe");
                free(subcmd);
                free(result);
                return NULL;
            }

            pid_t pid = fork();
            if (pid < 0) {
                perror("fork");
                close(pfd[0]);
                close(pfd[1]);
                free(subcmd);
                free(result);
                return NULL;
            }

            if (pid == 0) {
                close(pfd[0]);
                dup2(pfd[1], STDOUT_FILENO);
                close(pfd[1]);
                execute_line(subcmd);
                exit(0);
            }

            close(pfd[1]);
            char buf[512];
            ssize_t n;
            size_t sub_start = len;
            while ((n = read(pfd[0], buf, sizeof(buf))) > 0) {
                while (len + (size_t)n + 1 >= cap) {
                    cap *= 2;
                    result = realloc(result, cap);
                }
                memcpy(result + len, buf, (size_t)n);
                len += (size_t)n;
            }
            close(pfd[0]);
            while (waitpid(pid, NULL, 0) < 0 && errno == EINTR);

            /* Cắt bỏ các ký tự xuống dòng ở cuối output của lệnh con */
            while (len > sub_start && (result[len - 1] == '\n' || result[len - 1] == '\r')) {
                len--;
            }
            result[len] = '\0';
            free(subcmd);
            i = end;
        } else {
            if (len + 2 >= cap) {
                cap *= 2;
                result = realloc(result, cap);
            }
            result[len++] = input[i];
            result[len] = '\0';
        }
    }
    return result;
}

static void add_arg_with_glob(Command *cmd, const char *literal, const char *pattern, int has_wildcard) {
    if (!has_wildcard) {
        if (cmd->argc < MAX_ARGS - 1) {
            cmd->argv[cmd->argc++] = strdup(literal);
        }
        return;
    }

    glob_t g;
    int ret = glob(pattern, GLOB_NOCHECK, NULL, &g);
    if (ret == 0) {
        for (size_t i = 0; i < g.gl_pathc && cmd->argc < MAX_ARGS - 1; i++) {
            cmd->argv[cmd->argc++] = strdup(g.gl_pathv[i]);
        }
        globfree(&g);
    } else {
        if (cmd->argc < MAX_ARGS - 1) {
            cmd->argv[cmd->argc++] = strdup(literal);
        }
    }
}

/* Tách 1 cụm lệnh (giữa các dấu |) thành argv, file redirection và bung wildcards */
static int parse_single_command(const char *seg, Command *cmd) {
    memset(cmd, 0, sizeof(Command));
    size_t i = 0;

    while (seg[i] != '\0') {
        while (isspace((unsigned char)seg[i])) i++;
        if (seg[i] == '\0') break;

        /* Kiểm tra toán tử redirection: <, >, >> */
        if (seg[i] == '<' || seg[i] == '>') {
            char op = seg[i++];
            int is_append = 0;
            if (op == '>' && seg[i] == '>') {
                is_append = 1;
                i++;
            }
            while (isspace((unsigned char)seg[i])) i++;
            if (seg[i] == '\0') {
                fprintf(stderr, "Syntax error: missing filename after redirection\n");
                return -1;
            }

            char fname[MAX_LINE];
            size_t fidx = 0;
            int in_sq = 0, in_dq = 0;
            while (seg[i] != '\0' && (in_sq || in_dq || (!isspace((unsigned char)seg[i]) && seg[i] != '<' && seg[i] != '>'))) {
                if (seg[i] == '\'' && !in_dq) {
                    in_sq = !in_sq;
                } else if (seg[i] == '"' && !in_sq) {
                    in_dq = !in_dq;
                } else {
                    fname[fidx++] = seg[i];
                }
                i++;
            }
            fname[fidx] = '\0';

            if (op == '<') {
                free(cmd->in_file);
                cmd->in_file = strdup(fname);
            } else {
                free(cmd->out_file);
                cmd->out_file = strdup(fname);
                cmd->append_out = is_append;
            }
            continue;
        }

        /* Phân tích tham số thông thường kèm xử lý ngoặc đơn/kép và wildcards */
        char literal[MAX_LINE];
        char pattern[MAX_LINE];
        size_t lidx = 0, pidx = 0;
        int in_sq = 0, in_dq = 0;
        int has_wildcard = 0;

        while (seg[i] != '\0' && (in_sq || in_dq || (!isspace((unsigned char)seg[i]) && seg[i] != '<' && seg[i] != '>'))) {
            if (seg[i] == '\'' && !in_dq) {
                in_sq = !in_sq;
            } else if (seg[i] == '"' && !in_sq) {
                in_dq = !in_dq;
            } else {
                char c = seg[i];
                literal[lidx++] = c;
                if ((c == '*' || c == '?') && !in_sq && !in_dq) {
                    has_wildcard = 1;
                    pattern[pidx++] = c;
                } else {
                    /* Escape ký tự đặc biệt nếu nó nằm trong ngoặc để glob() không bung nhầm */
                    if ((c == '*' || c == '?' || c == '[' || c == '\\') && (in_sq || in_dq)) {
                        pattern[pidx++] = '\\';
                    }
                    pattern[pidx++] = c;
                }
            }
            i++;
        }

        if (in_sq || in_dq) {
            fprintf(stderr, "Syntax error: unclosed quote\n");
            return -1;
        }

        literal[lidx] = '\0';
        pattern[pidx] = '\0';
        add_arg_with_glob(cmd, literal, pattern, has_wildcard);
    }

    cmd->argv[cmd->argc] = NULL;
    return 0;
}

/* Bước 2: Tách toán tử chạy nền (&) và tách pipeline theo dấu | */
int parse_pipeline(const char *line, Pipeline *pl) {
    memset(pl, 0, sizeof(Pipeline));
    char *buf = strdup(line);
    if (!buf) return -1;

    /* Kiểm tra dấu & ở cuối dòng lệnh (ngoài ngoặc) */
    int in_sq = 0, in_dq = 0;
    int last_amp = -1;
    for (int i = 0; buf[i] != '\0'; i++) {
        if (buf[i] == '\'' && !in_dq) in_sq = !in_sq;
        else if (buf[i] == '"' && !in_sq) in_dq = !in_dq;
        else if (buf[i] == '&' && !in_sq && !in_dq) last_amp = i;
    }

    if (last_amp != -1) {
        int trailing_only_spaces = 1;
        for (int j = last_amp + 1; buf[j] != '\0'; j++) {
            if (!isspace((unsigned char)buf[j])) {
                trailing_only_spaces = 0;
                break;
            }
        }
        if (trailing_only_spaces) {
            pl->background = 1;
            buf[last_amp] = '\0';
        }
    }

    /* Tách các công đoạn qua dấu pipe (|) nằm ngoài ngoặc */
    in_sq = 0;
    in_dq = 0;
    char *start = buf;
    for (int i = 0; ; i++) {
        char c = buf[i];
        if (c == '\'' && !in_dq) in_sq = !in_sq;
        else if (c == '"' && !in_sq) in_dq = !in_dq;
        else if ((c == '|' && !in_sq && !in_dq) || c == '\0') {
            buf[i] = '\0';
            if (pl->num_cmds >= MAX_CMDS) {
                fprintf(stderr, "Error: too many pipes\n");
                free(buf);
                free_pipeline(pl);
                return -1;
            }
            if (parse_single_command(start, &pl->cmds[pl->num_cmds]) < 0) {
                free(buf);
                free_pipeline(pl);
                return -1;
            }
            if (pl->cmds[pl->num_cmds].argc == 0) {
                if (pl->num_cmds > 0 || c == '|') {
                    fprintf(stderr, "Syntax error near unexpected token `|'\n");
                    free(buf);
                    free_pipeline(pl);
                    return -1;
                }
            } else {
                pl->num_cmds++;
            }
            if (c == '\0') break;
            start = buf + i + 1;
        }
    }

    free(buf);
    return 0;
}

void free_pipeline(Pipeline *pl) {
    for (int i = 0; i < pl->num_cmds; i++) {
        for (int j = 0; j < pl->cmds[i].argc; j++) {
            free(pl->cmds[i].argv[j]);
        }
        free(pl->cmds[i].in_file);
        free(pl->cmds[i].out_file);
    }
}
