#include "styles.h"

// style of the user interface

static const char APP_CSS[] = 

"@define-color bg #F7F8FA;"
"@define-color surface #FFFFFF;"
"@define-color sidebar_bg #EEF0F3;"
"@define-color line #E3E6EA;"
"@define-color line_strong #D2D7DE;"
"@define-color text #1F2328;"
"@define-color text_muted #5F6670;"
"@define-color accent #1F6E8C;"
"@define-color accent_dark #185770;"
"@define-color accent_tint #E1EEF4;"

// base
"window { background-color: @bg; color: @text;"  
"   font-family: Inter, 'Segoe UI', Cantarell, sans-serif; font-size: 13px; }"
"separator { background-color: @line; min-height: 1px; min-width: 1px; }"

// sidebar
".sidebar { background-color: @sidebar_bg; border-right: 1px solid @line; padding: 22px 12px 16px 12px; }"
".brand { font-family: 'Source Serif 4', Georgia, serif; font-size: 18px; font-weight: 600; margin: 0 8px; }"
".sidebar-section { font-family: 'IBM Plex Mono', monospace; font-size: 10px; letter-spacing: 1px;"
"   color: @text_muted; margin: 0 12px 6px 12px; }"

// sidebar button
".nav-button { background-color: transparent; background-image: none; box-shadow: none; text-shadow: none;"
"   border: 1px solid transparent; border-radius: 8px; padding: 9px 12px;"
"   color: #343A42; font-weight: 500; font-size: 14px; }"
".nav-button image { color: #4B535E; -gtk-icon-style: symbolic; }"
".nav-button:hover { background-color: #E3E6EB; }"
".nav-button.active { background-color: @accent; border-color: @accent; color: #FFFFFF; font-weight: 600; }"
".nav-button.active image { color: #FFFFFF; }"
".nav-button.active:hover { background-color: @accent_dark; }"

// page text
".page-title { font-family: 'Source Serif 4', Georgia, serif; font-size: 30px; font-weight: 600; }"
".section-title { font-family: 'Source Serif 4', Georgia, serif; font-size: 20px; font-weight: 600; }"
".body-copy { font-size: 13px; color: @text_muted; }"
".muted { color: @text_muted; }"
".mono { font-family: 'IBM Plex Mono', monospace; font-size: 11px; letter-spacing: 1px; color: @text_muted;}"


// panels
".panel { background-color: @surface; border: 1px solid @line; border-radius: 12px;"
"  padding: 18px 22px; }"

// main buttons
".search-button { background-color: @accent; background-image: none; box-shadow: none; text-shadow: none;"
"   border: 1px solid @accent_dark; border-radius: 9px; padding: 9px 20px; font-weight: 600; }"
".search-button:hover { background-color: @accent_dark; }"
".search-button label { color: #FFFFFF; }"

// search boxes
"entry { background-color: @surface; background-image: none; color: @text;"
"   border: 1px solid @line_strong; border-radius: 9px; box-shadow: none; padding: 8px 12px; "
"   min-height: 24px; }"
"entry:focus { border-color: @accent; box-shadow: inset 0 0 0 1px @accent; }"

// selected rows in lists and tables
"treeview.view:selected, row:selected { background-color: @accent_tint; color: @text; }";

void styles_apply(GtkWidget *window) {
    GtkCssProvider *provider = gtk_css_provider_new();

    // load the CSS. if a line is wrong, GTK prints a warning, skips that line and keeps the rest
    gtk_css_provider_load_from_data(provider, APP_CSS, -1, NULL);

    // apply it to every window of the app
    gtk_style_context_add_provider_for_screen(gtk_widget_get_screen(window), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    // the screen keeps its own copy
    g_object_unref(provider);
}
