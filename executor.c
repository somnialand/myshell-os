#include "shell.h"

static void sigchld_handler(int signum) {
    (void)signum;
    int saved_errno = errno;
    while (waitpid(-1, NULL, WNOHANG) > 0);
    errno = saved_errno;
}

void setup_signals(void) {
    signal(SIGINT, SIG_IGN);
    signal(SIGTSTP, SIG_IGN);
    signal(SIGCHLD, sigchld_handler);
}

static int apply_redirections(Command *cmd) {
    if (cmd->in_file) {
        int fd = open(cmd->in_file, O_RDONLY);
        if (fd < 0) {
            perror(cmd->in_file);
            return -1;
        }
        if (dup2(fd, STDIN_FILENO) < 0) {
            perror("dup2");
            close(fd);
            return -1;
        }
        close(fd);
    }

    if (cmd->out_file) {
        int flags = O_WRONLY | O_CREAT | (cmd->append_out ? O_APPEND : O_TRUNC);
        int fd = open(cmd->out_file, flags, 0644);
        if (fd < 0) {
            perror(cmd->out_file);
            return -1;
        }
        if (dup2(fd, STDOUT_FILENO) < 0) {
            perror("dup2");
            close(fd);
            return -1;
        }
        close(fd);
    }
    return 0;
}

void execute_line(const char *raw_line) {
    char *expanded = expand_backticks(raw_line);
    if (!expanded) return;

    Pipeline pl;
    if (parse_pipeline(expanded, &pl) < 0 || pl.num_cmds == 0) {
        free(expanded);
        return;
    }

    /* Trường hợp 1 lệnh nội trú đơn lẻ chạy foreground: chạy trực tiếp ở shell cha */
    if (pl.num_cmds == 1 && !pl.background && is_builtin(pl.cmds[0].argv[0])) {
        int saved_in = dup(STDIN_FILENO);
        int saved_out = dup(STDOUT_FILENO);

        if (apply_redirections(&pl.cmds[0]) == 0) {
            run_builtin(&pl.cmds[0]);
        }

        dup2(saved_in, STDIN_FILENO);
        dup2(saved_out, STDOUT_FILENO);
        close(saved_in);
        close(saved_out);
        free_pipeline(&pl);
        free(expanded);
        return;
    }

    /* Tạo n - 1 đường ống (unnamed pipes) cho chuỗi n lệnh */
    int num_pipes = pl.num_cmds - 1;
    int pipes[MAX_CMDS][2];
    for (int i = 0; i < num_pipes; i++) {
        if (pipe(pipes[i]) < 0) {
            perror("pipe");
            for (int k = 0; k < i; k++) {
                close(pipes[k][0]);
                close(pipes[k][1]);
            }
            free_pipeline(&pl);
            free(expanded);
            return;
        }
    }

    pid_t pids[MAX_CMDS];
    for (int i = 0; i < MAX_CMDS; i++) pids[i] = -1;

    for (int i = 0; i < pl.num_cmds; i++) {
        pids[i] = fork();
        if (pids[i] < 0) {
            perror("fork");
            break;
        }

        if (pids[i] == 0) {
            /* Lệnh foreground nhận Ctrl+C bình thường; lệnh nền bỏ qua Ctrl+C */
            signal(SIGINT, pl.background ? SIG_IGN : SIG_DFL);
            signal(SIGTSTP, pl.background ? SIG_IGN : SIG_DFL);
            signal(SIGCHLD, SIG_DFL);

            /* Lệnh nền không có < file thì nối stdin vào /dev/null để tránh tranh bàn phím */
            if (pl.background && i == 0 && !pl.cmds[i].in_file) {
                int devnull = open("/dev/null", O_RDONLY);
                if (devnull >= 0) {
                    dup2(devnull, STDIN_FILENO);
                    close(devnull);
                }
            }

            if (i > 0) dup2(pipes[i - 1][0], STDIN_FILENO);
            if (i < num_pipes) dup2(pipes[i][1], STDOUT_FILENO);

            for (int j = 0; j < num_pipes; j++) {
                close(pipes[j][0]);
                close(pipes[j][1]);
            }

            if (apply_redirections(&pl.cmds[i]) < 0) exit(1);
            if (is_builtin(pl.cmds[i].argv[0])) exit(run_builtin(&pl.cmds[i]));

            execvp(pl.cmds[i].argv[0], pl.cmds[i].argv);
            perror(pl.cmds[i].argv[0]);
            exit(errno == EACCES ? 126 : 127);
        }
    }
/* Tiến trình cha đóng toàn bộ pipe để tiến trình đọc nhận được EOF */
    for (int i = 0; i < num_pipes; i++) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }

    if (pl.background) {
        pid_t last_pid = -1;
        for (int i = pl.num_cmds - 1; i >= 0; i--) {
            if (pids[i] > 0) {
                last_pid = pids[i];
                break;
            }
        }
        if (last_pid > 0) {
            printf("[bg] started pid %d\n", last_pid);
            fflush(stdout);
        }
    } else {
        for (int i = 0; i < pl.num_cmds; i++) {
            if (pids[i] > 0) {
                while (waitpid(pids[i], NULL, 0) < 0 && errno == EINTR);
            }
        }
    }

    /* Tiến trình cha đóng toàn bộ pipe để tiến trình đọc nhận được EOF */
    for (int i = 0; i < num_pipes; i++) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }

    if (pl.background) {
        printf("[bg] started pid %d\n", pids[pl.num_cmds - 1]);
    } else {
        for (int i = 0; i < pl.num_cmds; i++) {
            if (pids[i] > 0) {
                while (waitpid(pids[i], NULL, 0) < 0 && errno == EINTR);
            }
        }
    }

    free_pipeline(&pl);
    free(expanded);
}
