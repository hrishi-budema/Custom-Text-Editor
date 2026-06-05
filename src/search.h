/**
 * @file search.h
 * @brief Find and replace actions for the active editor buffer.
 */
#ifndef SEARCH_H
#define SEARCH_H

#include "app.h"

void search_find_next(AppWidgets *app);
void search_find_prev(AppWidgets *app);
void search_replace_current(AppWidgets *app);
void search_replace_all(AppWidgets *app);

#endif
