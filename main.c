#include <gtk/gtk.h>
#include "sidebar.h"
#include "pages.h"
#include "styles.h"

static void on_page_selected(comst char *page, gpointer user_data){
  (void)user_data;
  pages_show_page(page);
}

static void activate(GtkApplication *app, gpointer user_data){
  (void)user_data;

  GtkWidget *window = gtk_application_window_new(app);
  gtk_window_set_title(GTK_WINDOW(window), "Document Retrieval System");
  gtk_window_set_default_size(GTK_WINDOW(window), GTK_WIN_POS_CENTER);
  gtk_window_set_position(GTK_WINDOW(window), GTK_WIN_POS_CENTER);

  styles_apply(window);

  GtkWidget *layout = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_container_add(GTK_CONTAINER(window), layout);

  GtkWidget *sidebar = sidebar_create(on_page_selected, NULL);
  gtk_box_pack_start(GTK_BOX(layout), sidebar, FALSE, FALSE, 0);

  GtkWidget *pages = pages_create();
  gtk_box_pack_start(GTK_BOX(layout), pages, TRUE, TRUE);

  gtk_widget_show_all(window);
} 

int main(int argc, char **argv){
  GtkApplication *app = gtk_application_new("com.comp1028.documentretrieval",G_APPLICATION_DEFAULT_FLAGS);

  g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
  int status = g_application_run(G_APPLICATION(app), argc, argv);
  g_object_unref(app);
  return status;
}
