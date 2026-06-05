/**
 * @file ui_menu.h
 * @brief Construction helpers for the editor's hamburger menu.
 */
#ifndef UI_MENU_H
#define UI_MENU_H

#include "app.h"

/**
 * Build the hamburger GtkMenuButton, populate its popover with all menu
 * content, connect all menu and toggle signals, and set app->recent_files_box.
 *
 * Must be called AFTER app is fully initialised (features_init, highlight_init).
 * Returns the GtkMenuButton widget ready to be packed into the header bar.
 */
GtkWidget *build_hamburger_menu(AppWidgets *app);

#endif
