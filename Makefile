CC = gcc
CFLAGS = -Wall -Wextra -g
SRCS = main.c parser.c executor.c builtins.c

all: mysh mysh-app

mysh: $(SRCS) shell.h
	$(CC) $(CFLAGS) $(SRCS) -o mysh

mysh-app: mysh_gui.c
	$(CC) $(CFLAGS) $(shell pkg-config --cflags vte-2.91) mysh_gui.c -o mysh-app $(shell pkg-config --libs vte-2.91)

setup:
	sudo apt update && sudo apt install -y build-essential libvte-2.91-dev pkg-config

install: mysh mysh-app
	mkdir -p $(HOME)/.local/share/applications
	printf "[Desktop Entry]\nType=Application\nName=MyShell\nComment=Custom C Shell Application\nExec=$(CURDIR)/mysh-app\nIcon=utilities-terminal\nTerminal=false\nCategories=Development;System;\n" > $(HOME)/.local/share/applications/mysh.desktop
	chmod +x $(HOME)/.local/share/applications/mysh.desktop
	update-desktop-database $(HOME)/.local/share/applications 2>/dev/null || true

clean:
	rm -f mysh mysh-app
