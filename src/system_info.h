/**
 * @file system_info.h
 * @brief File-size and system-memory reporting for status messages.
 */
#ifndef SYSTEM_INFO_H
#define SYSTEM_INFO_H

#include "app.h"

/** Clear cached file-size and memory figures for the active document. */
void clear_system_info(AppWidgets *app);
/** Refresh file-size and RAM availability data for a path on disk. */
void update_system_info_for_path(AppWidgets *app, const gchar *path);
/** Return the editor process RAM usage in bytes, or 0 if unavailable. */
guint64 get_process_ram_usage_bytes(void);

#endif
