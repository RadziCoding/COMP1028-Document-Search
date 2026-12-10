#include "sidebar.h"

// the pages in the sidebar and their icons

static const char *PAGES[] = {
"Home", "Search", "Documents", "Index", "Statistics", "Evaluation", "Settings" 
};

static const char *ICONS[] = {
    "go-home-symbolic", "edit-find-symbolic", "folder-documents-symbolic", "view-list-symbolic", "x-office-spreadsheet-symbolic", "emblem-ok-symbolic", "emblem-system-symbolic"
};

// saved once in sidebar_create(), used by every button click
static PageNavigateFunc on_navigate = NULL;
static gpointer navigate_data = NULL;

// the button of the page currently shown 
static GtkWidget *active_button = NULL;

static void on_nav_clicked(GtkButton *button, gpointer user_data) {
    const char *page = user_data;  // page name given to g_signal_connect

    // move the highlight from the old button to this one
    if (active_button != NULL) {
        gtk_style_context_remove_class(gtk_widget_get_style_context(active_button), "active");
    }
    active_button = GTK_WIDGET(button);
    gtk_style_context_add_class(gtk_widget_get_style_context(active_button), "active");


    // tell main.c which page was chosen
    on_navigate(page, navigate_data);
}

// makes a label with a CSS class, aligned to the left
static GtkWidget *make_label(const char *text, const char *css_class) {
    GtkWidget *label = gtk_label_new(text);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(label), css_class);
    return label;
}

GtkWidget *sidebar_create(PageNavigateFunc navigate, gpointer user_data) {
    on_navigate = navigate;
    navigate_data = user_data;

    GtkWidget *sidebar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_size_request(sidebar, 232, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(sidebar), "sidebar");

    gtk_box_pack_start(GTK_BOX(sidebar), make_label("Document\nRetrieval System","brand"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sidebar), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 14);
    gtk_box_pack_start(GTK_BOX(sidebar), make_label("WORKSPACE", "sidebar-section"), FALSE, FALSE, 0);

    // one button per page: an icon and a label side by side
    for (int i = 0; i < 7; i++) {
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
        gtk_box_pack_start(GTK_BOX(row), gtk_image_new_from_icon_name(ICONS[i], GTK_ICON_SIZE_MENU), FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(row), gtk_label_new(PAGES[i]), FALSE, FALSE, 0);

        GtkWidget *button = gtk_button_new();
        gtk_style_context_add_class(gtk_widget_get_style_context(button), "nav-button");
        gtk_container_add(GTK_CONTAINER(button), row);

        // the page name is passed straight to the click handler
        g_signal_connect(button, "clicked", G_CALLBACK(on_nav_clicked), (gpointer)PAGES[i]);

        gtk_box_pack_start(GTK_BOX(sidebar), button, FALSE, FALSE, 0);

        // start with "Home" highlighted
        if (i == 0) {
            active_button = button;
            gtk_style_context_add_class(gtk_widget_get_style_context(button), "active");
        }
        
    }
    return sidebar;
    
}
