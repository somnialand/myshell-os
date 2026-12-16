#ifndef SHELL_H
#define SHELL_H

#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_LINE 4096
#define MAX_ARGS 256
#define MAX_CMDS 32

typedef struct {
    char *argv[MAX_ARGS];
    int argc;
    char *in_file;      /* Tệp chuyển hướng đầu vào (<) */
    char *out_file;     /* Tệp chuyển hướng đầu ra (>, >>) */
    int append_out;     /* 0: ghi đè (>), 1: ghi nối tiếp (>>) */
} Command;

typedef struct {
    Command cmds[MAX_CMDS];
    int num_cmds;
    int background;     /* 1 nếu có toán tử & ở cuối dòng lệnh */
} Pipeline;

/* parser.c */
char *expand_backticks(const char *input);
int parse_pipeline(const char *line, Pipeline *pl);
void free_pipeline(Pipeline *pl);

/* builtins.c */
int is_builtin(const char *cmd);
int run_builtin(Command *cmd);

/* executor.c */
void setup_signals(void);
void execute_line(const char *raw_line);

#endif
