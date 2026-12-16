#include "shell.h"

int main(void) {
    char line[MAX_LINE];
    char cwd[MAX_LINE];

    setup_signals();

    while (1) {
        if (getcwd(cwd, sizeof(cwd)) != NULL) {
            printf("\033[1;32mmysh\033[0m:\033[1;34m%s\033[0m$ ", cwd);
        } else {
            printf("mysh$ ");
        }
        fflush(stdout);

        if (fgets(line, sizeof(line), stdin) == NULL) {
            if (feof(stdin)) {
                printf("\n");
                break; /* Thoát sạch khi nhấn Ctrl+D */
            }
            clearerr(stdin);
            continue;
        }

        line[strcspn(line, "\n")] = '\0';
        if (line[0] == '\0') continue;

        execute_line(line);
    }

    return 0;
}
