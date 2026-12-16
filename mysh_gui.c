#include <gdk/gdkkeysyms.h>
#include <gtk/gtk.h>
#include <string.h>
#include <unistd.h>
#include <vte/vte.h>

typedef struct {
    GtkWidget *terminal;
    GtkWidget *menu;
    GtkWidget *copy_item;
} AppWidgets;

static void on_child_exited(VteTerminal *terminal, gint status, gpointer user_data) {
    (void)terminal;
    (void)status;
    gtk_window_close(GTK_WINDOW(user_data));
}

static void on_copy_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    vte_terminal_copy_clipboard_format(VTE_TERMINAL(user_data), VTE_FORMAT_TEXT);
}

static void on_paste_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    vte_terminal_paste_clipboard(VTE_TERMINAL(user_data));
}

static void on_select_all_activate(GtkMenuItem *item, gpointer user_data) {
    (void)item;
    vte_terminal_select_all(VTE_TERMINAL(user_data));
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *event, gpointer user_data) {
    (void)user_data;
    guint modifiers = event->state & gtk_accelerator_get_default_mod_mask();
    if (modifiers == (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) {
        switch (gdk_keyval_to_lower(event->keyval)) {
            case GDK_KEY_c:
                vte_terminal_copy_clipboard_format(VTE_TERMINAL(widget), VTE_FORMAT_TEXT);
                return TRUE;
            case GDK_KEY_v:
                vte_terminal_paste_clipboard(VTE_TERMINAL(widget));
                return TRUE;
            case GDK_KEY_a:
                vte_terminal_select_all(VTE_TERMINAL(widget));
                return TRUE;
            default:
                break;
        }
    }
    return FALSE;
}

static gboolean on_button_press(GtkWidget *widget, GdkEventButton *event, gpointer user_data) {
    (void)widget;
    AppWidgets *app = (AppWidgets *)user_data;
    if (event->type == GDK_BUTTON_PRESS && event->button == 3) {
        gtk_widget_set_sensitive(
            app->copy_item,
            vte_terminal_get_has_selection(VTE_TERMINAL(app->terminal))
        );
        gtk_menu_popup_at_pointer(GTK_MENU(app->menu), (GdkEvent *)event);
        return TRUE;
    }
    return FALSE;
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);

    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window), "MyShell - OS Shell Application");
    gtk_window_set_default_size(GTK_WINDOW(window), 880, 540);
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *terminal = vte_terminal_new();
    vte_terminal_set_scrollback_lines(VTE_TERMINAL(terminal), 5000);
    g_signal_connect(terminal, "child-exited", G_CALLBACK(on_child_exited), window);
    g_signal_connect(terminal, "key-press-event", G_CALLBACK(on_key_press), NULL);
    gtk_container_add(GTK_CONTAINER(window), terminal);

    GtkWidget *menu = gtk_menu_new();
    gtk_menu_attach_to_widget(GTK_MENU(menu), terminal, NULL);

    GtkWidget *copy_item = gtk_menu_item_new_with_label("Copy  (Ctrl+Shift+C)");
    GtkWidget *paste_item = gtk_menu_item_new_with_label("Paste  (Ctrl+Shift+V)");
    GtkWidget *select_all_item = gtk_menu_item_new_with_label("Select All  (Ctrl+Shift+A)");

    g_signal_connect(copy_item, "activate", G_CALLBACK(on_copy_activate), terminal);
    g_signal_connect(paste_item, "activate", G_CALLBACK(on_paste_activate), terminal);
    g_signal_connect(select_all_item, "activate", G_CALLBACK(on_select_all_activate), terminal);

    gtk_menu_shell_append(GTK_MENU_SHELL(menu), copy_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), paste_item);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), select_all_item);
    gtk_widget_show_all(menu);

    AppWidgets app = { terminal, menu, copy_item };
    g_signal_connect(terminal, "button-press-event", G_CALLBACK(on_button_press), &app);

    char exe_path[4096];
    char shell_path[4104];
    ssize_t len = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
    if (len != -1) {
        exe_path[len] = '\0';
        char *slash = strrchr(exe_path, '/');
        if (slash) *slash = '\0';
        snprintf(shell_path, sizeof(shell_path), "%s/mysh", exe_path);
    } else {
        snprintf(shell_path, sizeof(shell_path), "./mysh");
    }

    char *shell_argv[] = { shell_path, NULL };
    vte_terminal_spawn_async(
        VTE_TERMINAL(terminal),
        VTE_PTY_DEFAULT,
        NULL,
        shell_argv,
        NULL,
        G_SPAWN_DEFAULT,
        NULL, NULL, NULL,
        -1,
        NULL, NULL, NULL
    );

    gtk_widget_show_all(window);
    gtk_main();
    return 0;
}
