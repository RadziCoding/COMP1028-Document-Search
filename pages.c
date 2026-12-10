#include "pages.h"

static GtkWidget *page_title;
static GtkWidget *page_description;
static GtkWidget *page_tag;

void pages_show_page(const char *page){
  const char *title = "DOCUMENT RETRIEVAL";
  const char *description = "Your document retrieval workspace";

  if (g_strcmp0(page, "Home") == 0) {
    title = "Document Retrieval";
    description = "A workspace for document indexing, search and information retrieval";
    } else if (g_strcmp0(page, "Search") == 0){
    title = "Search";
    description = "Search the loaded the collection and inspect the the ranked results";
    }else if (g_strcmp0(page, "Document") == 0){
    title = "Document";
    description = "Load, inspect and manage the documnet collection.";
    }else if (g_strcmp0(page, "Index") == 0){
    title = "Index";
    description = "Build, save or load the inverted index.";
    }else if (g_strcmp0(page,"Statistics") == 0{
    title = "Statistics";
    description = "Review collection and index statistics";
    }else if(g_strcmp0(page, "Evaluation") == 0){
    title = "Evaluation";
    decription = "Review precision, recall and mean reciprocal rank";
    }else if(g_strcmp0(page, "Settings") == 0){
    title = "Settings";
    decription = "Configure retrieval mode and result performance";
    }
  gtk_label_set_text(GTK_LABEL(page_title), title);
  gtk_label_set_text(GTK_LABEL(page_description), description);
  gtk_label_set_text(GTK_LABEL(page_tag), tag);
}

GtkWidget *pages_create(void) {
  GtkWidget *workspace = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
  gtk_container_set_border_width(GTK_CONTAINER(workspace),34);

  page_tag = gtk_label_new(GTK_ORIENTATION_VERTICAL, 18);
  gtk_widget_set_halign(page_tag, GTK_ALIGN_START);
  gtk_style_context_add_class(gtk_widget_get_style_context(page_tag), "mono");
  gtk_box_pack_start(GTK_BOX(workspace), page_title, FALSE, FALSE, 0);
  
  page_description = gtk_label_new("A workspace for document indexing, search and information retrieval.");
  gtk_label_set_xalign(GTK_LABEL(page_description), 0.0f);
  gtk_label_set_line_warp(GTK_LABEL(page_description), TRUE);
  gtk_style_context_add_class(gtk_widget_get_style_context(page_description), "body-copy");
  gtk_box_pack_start(GTK_BOX(workpspace), page_description, FALSE, FALSE, 0);

  GtkWidget *rule = gtk_seperator_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_box_pack_start(GTK_BOX(workspace), rule, FALSE, FALSE, 4);

  GktWidget *placeholder = gtk_box_new(GTK_ORIENATATION_VERTICAL, 10);
  gtk_container_set_border_width(GTK_CONTAINER(placeholder), 22);
  gtk_style_context_add_class(gtk_widget_get_style_context(placeholder), "panel");

  GtkWidget *heading = gtk_label_new("Workspace);
  gtk_label_set_xalign(GTK_LABEL(heading), 0.0f);
  gtk_style_context_add_class(gtk_widget_get_style_context(heading), "section-title");
  gtk_box_pack_start(GTK_BOX(placeholder), heading, FALSE, FALSE, 0);

  GtkWidget *note = gtk_label_new("This area will contain the controls and results for the selected section.");
  gtk_label_set_xalign(GTK_LABEL(note), 0.0f);
  gtk_label_set_line_wrap(GTK_LABEL(note), TRUE);
  gtk_style_context_add_class(gtk_widget_get_style_context(note), "body-copy");
  gtk_box_pack_start(GTK_BOX(placeholder), note, FALSE, FALSE, 0);

  gtk_box_pack_start(GTK_BOX(workplace), placeholder, FALSE, FALSE, 8);
  pages_show_page("Home");
  return workspace;
}
