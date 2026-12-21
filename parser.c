#include "shell.h"

/* Hàm phụ: nối 1 ký tự vào buffer động, kiểm tra NULL khi realloc */
static int append_char(char **buf, size_t *len, size_t *cap, char ch) {
    if (*len + 2 >= *cap) {
        size_t new_cap = (*cap) * 2;
        char *tmp = realloc(*buf, new_cap);
        if (!tmp) {
            perror("realloc");
            return -1;
        }
        *buf = tmp;
        *cap = new_cap;
    }
    (*buf)[(*len)++] = ch;
    (*buf)[*len] = '\0';
    return 0;
}

/* Giải phóng toàn bộ bộ nhớ động bên trong 1 Command */
static void free_command(Command *cmd) {
    for (int i = 0; i < cmd->argc; i++) {
        free(cmd->argv[i]);
        cmd->argv[i] = NULL;
    }
    cmd->argc = 0;
    free(cmd->in_file);
    cmd->in_file = NULL;
    free(cmd->out_file);
    cmd->out_file = NULL;
    cmd->append_out = 0;
}

/* Bước 1: Thực thi lệnh trong cặp dấu huyền `...` (hỗ trợ in_dq và escape \) */
char *expand_backticks(const char *input) {
    size_t cap = MAX_LINE;
    size_t len = 0;
    char *result = malloc(cap);
    if (!result) return NULL;
    result[0] = '\0';

    int in_sq = 0;
    int in_dq = 0;

    for (size_t i = 0; input[i] != '\0'; i++) {
        char c = input[i];

        /* Xử lý escape \ khi không ở trong ngoặc đơn */
        if (!in_sq && c == '\\') {
            char next = input[i + 1];
            if (in_dq) {
                /* Trong ngoặc kép: chỉ giữ escape cho ", `, \ để không phá \n, \t, \. */
                if (next == '"' || next == '`' || next == '\\') {
                    if (append_char(&result, &len, &cap, '\\') < 0 ||
                        append_char(&result, &len, &cap, next) < 0) {
                        free(result);
                        return NULL;
                    }
                    i++;
                    continue;
                }
            } else if (next != '\0') {
                /* Ngoài ngoặc: giữ nguyên cặp \x để bước parse sau xử lý */
                if (append_char(&result, &len, &cap, '\\') < 0 ||
                    append_char(&result, &len, &cap, next) < 0) {
                    free(result);
                    return NULL;
                }
                i++;
                continue;
            }
        }

        if (c == '\'' && !in_dq) {
            in_sq = !in_sq;
            if (append_char(&result, &len, &cap, c) < 0) {
                free(result);
                return NULL;
            }
            continue;
        }

        if (c == '"' && !in_sq) {
            in_dq = !in_dq;
            if (append_char(&result, &len, &cap, c) < 0) {
                free(result);
                return NULL;
            }
            continue;
        }

        if (c == '`' && !in_sq) {
            size_t rem = strlen(input + i);
            char *subcmd = malloc(rem + 1);
            if (!subcmd) {
                perror("malloc");
                free(result);
                return NULL;
            }

            size_t slen = 0;
            size_t end = i + 1;
            while (input[end] != '\0' && input[end] != '`') {
                if (input[end] == '\\' &&
                    (input[end + 1] == '`' || input[end + 1] == '\\' ||
                     (in_dq && input[end + 1] == '"'))) {
                    subcmd[slen++] = input[end + 1];
                    end += 2;
                } else {
                    subcmd[slen++] = input[end++];
                }
            }

            if (input[end] == '\0') {
                fprintf(stderr, "Syntax error: unclosed backtick `\n");
                free(subcmd);
                free(result);
                return NULL;
            }
            subcmd[slen] = '\0';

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
                free(subcmd);
                free(result);
                exit(0);
            }

            close(pfd[1]);
            char buf[512];
            ssize_t n;
            size_t sub_start = len;
            while ((n = read(pfd[0], buf, sizeof(buf))) > 0) {
                while (len + (size_t)n + 1 >= cap) {
                    size_t new_cap = cap * 2;
                    char *tmp = realloc(result, new_cap);
                    if (!tmp) {
                        perror("realloc");
                        close(pfd[0]);
                        while (waitpid(pid, NULL, 0) < 0 && errno == EINTR);
                        free(subcmd);
                        free(result);
                        return NULL;
                    }
                    result = tmp;
                    cap = new_cap;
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
            if (append_char(&result, &len, &cap, c) < 0) {
                free(result);
                return NULL;
            }
        }
    }
    return result;
}

static int add_arg_with_glob(Command *cmd, const char *literal, const char *pattern, int has_wildcard) {
    if (!has_wildcard) {
        if (cmd->argc < MAX_ARGS - 1) {
            char *dup = strdup(literal);
            if (!dup) {
                perror("strdup");
                return -1;
            }
            cmd->argv[cmd->argc++] = dup;
        }
        return 0;
    }

    glob_t g;
    int ret = glob(pattern, 0, NULL, &g);
    if (ret == 0) {
        for (size_t i = 0; i < g.gl_pathc && cmd->argc < MAX_ARGS - 1; i++) {
            char *dup = strdup(g.gl_pathv[i]);
            if (!dup) {
                perror("strdup");
                globfree(&g);
                return -1;
            }
            cmd->argv[cmd->argc++] = dup;
        }
        globfree(&g);
    } else {
        if (cmd->argc < MAX_ARGS - 1) {
            char *dup = strdup(literal);
            if (!dup) {
                perror("strdup");
                return -1;
            }
            cmd->argv[cmd->argc++] = dup;
        }
    }
    return 0;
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
            if (seg[i] == '\0' || seg[i] == '<' || seg[i] == '>') {
                fprintf(stderr, "Syntax error: missing filename after redirection\n");
                free_command(cmd);
                return -1;
            }

            char fname[MAX_LINE];
            size_t fidx = 0;
            int in_sq = 0, in_dq = 0;
            while (seg[i] != '\0' && (in_sq || in_dq || (!isspace((unsigned char)seg[i]) && seg[i] != '<' && seg[i] != '>'))) {
                char c = seg[i];
                if (!in_sq && c == '\\') {
                    char next = seg[i + 1];
                    if (in_dq) {
                        if (next == '"' || next == '`' || next == '\\') {
                            if (fidx + 1 < MAX_LINE) fname[fidx++] = next;
                            i += 2;
                            continue;
                        }
                    } else if (next != '\0') {
                        if (fidx + 1 < MAX_LINE) fname[fidx++] = next;
                        i += 2;
                        continue;
                    }
                }

                if (c == '\'' && !in_dq) {
                    in_sq = !in_sq;
                } else if (c == '"' && !in_sq) {
                    in_dq = !in_dq;
                } else {
                    if (fidx + 1 < MAX_LINE) fname[fidx++] = c;
                }
                i++;
            }
            if (in_sq || in_dq) {
                fprintf(stderr, "Syntax error: unclosed quote\n");
                free_command(cmd);
                return -1;
            }
            fname[fidx] = '\0';

            char *dup = strdup(fname);
            if (!dup) {
                perror("strdup");
                free_command(cmd);
                return -1;
            }
            if (op == '<') {
                free(cmd->in_file);
                cmd->in_file = dup;
            } else {
                free(cmd->out_file);
                cmd->out_file = dup;
                cmd->append_out = is_append;
            }
            continue;
        }

        /* Phân tích tham số thông thường kèm xử lý ngoặc đơn/kép, escape \ và wildcards */
        char literal[MAX_LINE];
        char pattern[MAX_LINE];
        size_t lidx = 0, pidx = 0;
        int in_sq = 0, in_dq = 0;
        int has_wildcard = 0;

        while (seg[i] != '\0' && (in_sq || in_dq || (!isspace((unsigned char)seg[i]) && seg[i] != '<' && seg[i] != '>'))) {
            char c = seg[i];
            if (!in_sq && c == '\\') {
                char next = seg[i + 1];
                if ((in_dq && (next == '"' || next == '`' || next == '\\')) ||
                    (!in_dq && next != '\0')) {
                    if (lidx + 1 < MAX_LINE) literal[lidx++] = next;
                    if (next == '*' || next == '?' || next == '[' || next == '\\') {
                        if (pidx + 2 < MAX_LINE) {
                            pattern[pidx++] = '\\';
                            pattern[pidx++] = next;
                        }
                    } else {
                        if (pidx + 1 < MAX_LINE) pattern[pidx++] = next;
                    }
                    i += 2;
                    continue;
                }
            }

            if (c == '\'' && !in_dq) {
                in_sq = !in_sq;
            } else if (c == '"' && !in_sq) {
                in_dq = !in_dq;
            } else {
                if (lidx + 1 < MAX_LINE) literal[lidx++] = c;
                if ((c == '*' || c == '?') && !in_sq && !in_dq) {
                    has_wildcard = 1;
                    if (pidx + 1 < MAX_LINE) pattern[pidx++] = c;
                } else {
                    /* Escape ký tự đặc biệt nếu nằm trong ngoặc để glob() không bung nhầm */
                    if ((c == '*' || c == '?' || c == '[' || c == '\\') && (in_sq || in_dq)) {
                        if (pidx + 2 < MAX_LINE) {
                            pattern[pidx++] = '\\';
                            pattern[pidx++] = c;
                        }
                    } else {
                        if (pidx + 1 < MAX_LINE) pattern[pidx++] = c;
                    }
                }
            }
            i++;
        }

        if (in_sq || in_dq) {
            fprintf(stderr, "Syntax error: unclosed quote\n");
            free_command(cmd);
            return -1;
        }

        literal[lidx] = '\0';
        pattern[pidx] = '\0';
        if (add_arg_with_glob(cmd, literal, pattern, has_wildcard) < 0) {
            free_command(cmd);
            return -1;
        }
    }

    cmd->argv[cmd->argc] = NULL;
    return 0;
}

/* Bước 2: Tách toán tử chạy nền (&) và tách pipeline theo dấu | (tôn trọng ngoặc và \) */
int parse_pipeline(const char *line, Pipeline *pl) {
    memset(pl, 0, sizeof(Pipeline));
    char *buf = strdup(line);
    if (!buf) return -1;

    /* Kiểm tra dấu & ở cuối dòng lệnh (ngoài ngoặc và không bị escape) */
    int in_sq = 0, in_dq = 0;
    int last_amp = -1;
    for (int i = 0; buf[i] != '\0'; i++) {
        char c = buf[i];
        if (!in_sq && c == '\\') {
            char next = buf[i + 1];
            if ((in_dq && (next == '"' || next == '`' || next == '\\')) ||
                (!in_dq && next != '\0')) {
                i++;
                continue;
            }
        }
        if (c == '\'' && !in_dq) in_sq = !in_sq;
        else if (c == '"' && !in_sq) in_dq = !in_dq;
        else if (c == '&' && !in_sq && !in_dq) last_amp = i;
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

    /* Tách các công đoạn qua dấu pipe (|) nằm ngoài ngoặc và không bị escape */
    in_sq = 0;
    in_dq = 0;
    char *start = buf;
    for (int i = 0; ; i++) {
        char c = buf[i];
        if (!in_sq && c == '\\') {
            char next = buf[i + 1];
            if ((in_dq && (next == '"' || next == '`' || next == '\\')) ||
                (!in_dq && next != '\0')) {
                i++;
                continue;
            }
        }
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
                free_command(&pl->cmds[pl->num_cmds]);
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
        free_command(&pl->cmds[i]);
    }
    pl->num_cmds = 0;
}
