/**
 * @file system_info.h
 * @brief File-size and system-memory reporting for status messages.
 */
#ifndef SYSTEM_INFO_H
#define SYSTEM_INFO_H

#include "app.h"

void clear_system_info(AppWidgets *app);
void update_system_info_for_path(AppWidgets *app, const gchar *path);
guint64 get_process_ram_usage_bytes(void);

#endif
