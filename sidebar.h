#ifndef SIDEBAR_H
#define SIDEBAR_H
#include <gtk/gtk.h>

// function that gets called when a sidebar button is clicked
typedef void (*PageNavigateFunc)(const char *page, gpointer user_data);

// builds the sidebar and returns it
GtkWidget *sidebar_create(PageNavigateFunc navigate, gpointer user_data);

#endif
