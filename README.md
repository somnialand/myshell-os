# MyShell — C + GTK3/VTE

A Linux shell built with POSIX system calls (`fork`, `execvp`, `pipe`, `dup2`, `waitpid`), paired with a standalone desktop window (`mysh-app`) using GTK3/VTE.

## File Structure

```text
mysh/
├── shell.h         # Shared structs, constants, and prototypes for the core shell
├── main.c          # Read/execute loop, prompt, SIGCHLD (zombie reaping) & SIGINT (Ctrl+C) handling
├── parser.c        # Tokenization, quotes ('..', "..", `..`), operators (<, >, >>, |, &) & wildcards (*, ?)
├── executor.c      # External commands, I/O redirection, multi-stage pipes, and background jobs (&)
├── builtins.c      # Built-in commands: cd, pwd, echo (-e), exit
├── mysh_gui.c      # GTK3 + VteTerminal window embedding ./mysh, right-click menu & Copy/Paste shortcuts
├── Makefile        # Automates dependency setup, CLI/GUI builds, menu shortcut install, and clean
├── .gitignore      # Excludes compiled binaries (mysh, mysh-app, *.o) from Git
├── .gitattributes  # Enforces LF line endings for Makefile, *.c, *.h (prevents Windows CRLF issues)
└── README.md       # This guide
```

*Running `make` generates two executables—`mysh` (CLI) and `mysh-app` (GUI)—which are excluded from Git.*

## How to Run (Ubuntu / Debian)

Open the **native Ubuntu Terminal** (`Ctrl + Alt + T`) inside the `mysh` directory:

```bash
# 1. Install build tools & GTK3/VTE libraries (first time only)
make setup

# 2. Compile mysh and mysh-app
make

# 3. Run the application
./mysh-app      # Open standalone GUI window (type exit to close)
# or:
./mysh          # Run directly in the Terminal

# 4. Add the MyShell icon to the Ubuntu app menu (optional)
make install
```

- Clean rebuild: `make clean && make`.
- Shortcuts in **MyShell**: `Ctrl+Shift+C` (Copy), `Ctrl+Shift+V` (Paste), `Ctrl+Shift+A` (Select All), or use the right-click menu. `Ctrl+C` remains reserved for interrupting running commands (`SIGINT`).

## Notes

- **Environment:** Only compiles and runs on Ubuntu/Debian (or WSL2/VM); use Windows only for editing code and pushing to Git.
- **`GLib-GIO-ERROR ... antialiasing` error:** Usually caused by launching `./mysh-app` inside VS Code's integrated terminal or an active `.venv`. Use the **native Terminal** (`Ctrl + Alt + T`), launch from the **MyShell** menu icon, or run:
  ```bash
  deactivate 2>/dev/null || true
  env -u GSETTINGS_SCHEMA_DIR -u GTK_MODULES -u LD_LIBRARY_PATH XDG_DATA_DIRS=/usr/share:/usr/local/share ./mysh-app
  ```
- **`Permission denied` after copying via USB:** Run `make clean && make` to rebuild cleanly with executable permissions.
- **Git & paths:** Keep `.gitattributes` intact (`LF` endings) and do not replace leading tabs in `Makefile` with spaces. If you move the `mysh` directory, re-run `make install`.
- **Syntax limitations:** `mysh` does not support Here-Docs (`<< 'EOF'`) or `#` comments like Bash—when testing inside `mysh`, paste clean commands without comments.
