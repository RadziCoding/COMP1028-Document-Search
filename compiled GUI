// GTK library and function declarations required by the GUI
#include <gtk/gtk.h>
typedef void (*PageNavigateFunc) (const char *page, gpointer user_data);

GtkWidget *pages_create(void);

void pages_show_page(const char *page);

GtkWidget *sidebar_create(PageNavigateFunc navigate, gpointer user_data);

void styles_apply(GtkWidget *window);

// Page navigation callback
static void on_page_selected(const char *page, gpointer user_data){
  (void)user_data;
  pages_show_page(page);
}

// Main window 
static void activate(GtkApplication *app, gpointer user_data){
  (void)user_data;

  GtkWidget *window = gtk_application_window_new(app);
  gtk_window_set_title(GTK_WINDOW(window), "Document Retrieval System");
  gtk_window_set_default_size(GTK_WINDOW(window), 1180, 760);
  gtk_window_set_position(GTK_WINDOW(window), GTK_WIN_POS_CENTER);

// Applies the application's visual theme and CSS styling 
  styles_apply(window);

// Creates the main horizontal layout to hold the sidebar and page content 
  GtkWidget *layout = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_container_add(GTK_CONTAINER(window), layout);

  // Creates the navigation sidebar and connects it to the page selection callback 
  GtkWidget *sidebar = sidebar_create(on_page_selected, NULL);
  gtk_box_pack_start(GTK_BOX(layout), sidebar, FALSE, FALSE, 0);

  // Create the main content area where the selected page is displayed
  GtkWidget *pages = pages_create();
  gtk_box_pack_start(GTK_BOX(layout), pages, TRUE, TRUE, 0);

  // Displays the completed application window and all its child widgets 
  gtk_widget_show_all(window);
} 

int main(int argc, char **argv /* Creates the GTK application with a unique application identifier */){
  GtkApplication *app = gtk_application_new("com.comp1028.documentretrieval",G_APPLICATION_DEFAULT_FLAGS);

// Connects the application activation siganl to the main window setup function
  g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
// Starts the GTK event loop and handles application events 
  int status = g_application_run(G_APPLICATION(app), argc, argv);
// Releases the app after execution is done
  g_object_unref(app);
  return status;
}

// Page management 
static GtkWidget *page_title;
static GtkWidget *page_description;
static GtkWidget *page_tag;
 //Sets default content before checking which page ahs been selected 
void pages_show_page(const char *page){
  const char *title = "DOCUMENT RETRIEVAL";
  const char *description = "Your document retrieval workspace";

  if (g_strcmp0(page, "Home") == 0) {
    title = "Document Retrieval";
    description = "A workspace for document indexing, search and information retrieval";
    } else if (g_strcmp0(page, "Search") == 0){
    title = "Search";
    description = "Search the loaded collection and inspect the the ranked results";
    }else if (g_strcmp0(page, "Documents") == 0){
    title = "Documents";
    description = "Load, inspect and manage the document collection.";
    }else if (g_strcmp0(page, "Index") == 0){
    title = "Index";
    description = "Build, save or load the inverted index.";
    }else if (g_strcmp0(page,"Statistics") == 0){
    title = "Statistics";
    description = "Review collection and index statistics";
    }else if(g_strcmp0(page, "Evaluation") == 0){
    title = "Evaluation";
    description = "Review precision, recall and mean reciprocal rank";
    }else if(g_strcmp0(page, "Settings") == 0){
    title = "Settings";
    description = "Configure retrieval mode and result preferences";
    }
  // Updates the visible labels with the content of the selected pages 
  gtk_label_set_text(GTK_LABEL(page_title), title);
  gtk_label_set_text(GTK_LABEL(page_description), description);
  gtk_label_set_text(GTK_LABEL(page_tag), page);
}
// Creates the vertical workspace container for the page components 
GtkWidget *pages_create(void) {
  GtkWidget *workspace = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
  gtk_container_set_border_width(GTK_CONTAINER(workspace),34);

// Creates the vertical workspace container for the page components 
  page_tag = gtk_label_new("Home");
  gtk_box_pack_start(GTK_BOX(workspace), page_tag, FALSE, FALSE, 0);
  page_title = gtk_label_new("Document Retrieval");
  gtk_label_set_xalign(GTK_LABEL(page_title), 0.0f);
  gtk_style_context_add_class(gtk_widget_get_style_context(page_title), "page-title");
  gtk_widget_set_halign(page_tag, GTK_ALIGN_START);
  gtk_style_context_add_class(gtk_widget_get_style_context(page_tag), "mono");
  gtk_box_pack_start(GTK_BOX(workspace), page_title, FALSE, FALSE, 0);

// Creates the descriptive text displayed below the page heading 
  page_description = gtk_label_new("A workspace for document indexing, search and information retrieval.");
  gtk_label_set_xalign(GTK_LABEL(page_description), 0.0f);
  gtk_label_set_line_wrap(GTK_LABEL(page_description), TRUE);
  gtk_style_context_add_class(gtk_widget_get_style_context(page_description), "body-copy");
  gtk_box_pack_start(GTK_BOX(workspace), page_description, FALSE, FALSE, 0);

// Adds a horizontal separtor btw the page intro and workspace 
  GtkWidget *rule = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_box_pack_start(GTK_BOX(workspace), rule, FALSE, FALSE, 4);

// page related controls and results 
  GtkWidget *placeholder = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_container_set_border_width(GTK_CONTAINER(placeholder), 22);
  gtk_style_context_add_class(gtk_widget_get_style_context(placeholder), "panel");

// Heading for workspace panel
  GtkWidget *heading = gtk_label_new("Workspace");
  gtk_label_set_xalign(GTK_LABEL(heading), 0.0f);
  gtk_style_context_add_class(gtk_widget_get_style_context(heading), "section-title");
  gtk_box_pack_start(GTK_BOX(placeholder), heading, FALSE, FALSE, 0);

// Intro text for the workspace area 
  GtkWidget *note = gtk_label_new("This area will contain the controls and results for the selected section.");
  gtk_label_set_xalign(GTK_LABEL(note), 0.0f);
  gtk_label_set_line_wrap(GTK_LABEL(note), TRUE);
  gtk_style_context_add_class(gtk_widget_get_style_context(note), "body-copy");
  gtk_box_pack_start(GTK_BOX(placeholder), note, FALSE, FALSE, 0);

  gtk_box_pack_start(GTK_BOX(workspace), placeholder, FALSE, FALSE, 8);
// Sets Home as default page when app launches initially
  pages_show_page("Home");
  return workspace; // completed work is returned to main app window 
}
  #ifndef SIDEBAR_H
#define SIDEBAR_H


// function that gets called when a sidebar button is clicked
typedef void (*PageNavigateFunc)(const char *page, gpointer user_data);

// builds the sidebar and returns it
GtkWidget *sidebar_create(PageNavigateFunc navigate, gpointer user_data);

#endif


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
    if (on_navigate != NULL){
    on_navigate(page, navigate_data);
    }
    
}
