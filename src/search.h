/**
 * @file search.h
 * @brief Find/replace in the active buffer plus current-document result listing.
 */
#ifndef SEARCH_H
#define SEARCH_H

#include "app.h"

void search_find_next(AppWidgets *app);
void search_find_prev(AppWidgets *app);
void search_replace_current(AppWidgets *app);
void search_replace_all(AppWidgets *app);
void open_find_in_files_dialog(AppWidgets *app);

#endif
