#include "system_info.h"

#ifdef __linux__
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <unistd.h>
#endif

void clear_system_info(AppWidgets *app) {
    app->has_file_size = FALSE;
    app->current_file_size_bytes = 0;
    app->has_total_ram = FALSE;
    app->total_ram_bytes = 0;
    app->has_available_ram = FALSE;
    app->available_ram_bytes = 0;
}

#ifdef __linux__
static void query_file_size(AppWidgets *app, GFile *file) {
    char *path = g_file_get_path(file);

    if (path == NULL) {
        return;
    }

    struct stat file_stat;

    if (stat(path, &file_stat) == 0 && S_ISREG(file_stat.st_mode)) {
        app->has_file_size = TRUE;
        app->current_file_size_bytes = (goffset)file_stat.st_size;
    }

    g_free(path);
}

static void query_total_ram_from_sysconf(AppWidgets *app) {
    long page_count = sysconf(_SC_PHYS_PAGES);
    long page_size = sysconf(_SC_PAGESIZE);

    if (page_count > 0 && page_size > 0) {
        app->has_total_ram = TRUE;
        app->total_ram_bytes = (guint64)page_count * (guint64)page_size;
    }
}

static void query_available_ram_from_proc(AppWidgets *app) {
    FILE *meminfo = fopen("/proc/meminfo", "r");

    if (meminfo == NULL) {
        return;
    }

    char label[64];
    unsigned long value_kb = 0;
    char unit[32];

    while (fscanf(meminfo, "%63s %lu %31s", label, &value_kb, unit) == 3) {
        if (strcmp(label, "MemAvailable:") == 0) {
            app->has_available_ram = TRUE;
            app->available_ram_bytes = (guint64)value_kb * 1024u;
            break;
        }
    }

    fclose(meminfo);
}

static void query_ram_info(AppWidgets *app) {
    struct sysinfo info;

    if (sysinfo(&info) == 0) {
        app->has_total_ram = TRUE;
        app->total_ram_bytes = (guint64)info.totalram * (guint64)info.mem_unit;
        app->has_available_ram = TRUE;
        app->available_ram_bytes = (guint64)info.freeram * (guint64)info.mem_unit;
    }

    query_available_ram_from_proc(app);

    if (!app->has_total_ram) {
        query_total_ram_from_sysconf(app);
    }
}
#endif

void update_system_info_for_file(AppWidgets *app, GFile *file) {
    clear_system_info(app);

#ifdef __linux__
    query_file_size(app, file);
    query_ram_info(app);
#else
    (void)file;
#endif
}

void update_system_info_for_path(AppWidgets *app, const gchar *path) {
    GFile *file;

    if (path == NULL || path[0] == '\0') {
        clear_system_info(app);
        return;
    }

    file = g_file_new_for_path(path);
    update_system_info_for_file(app, file);
    g_object_unref(file);
}

guint64 get_process_ram_usage_bytes(void) {
#ifdef __linux__
    FILE *status = fopen("/proc/self/status", "r");
    char line[256];
    unsigned long value_kb = 0;

    if (status == NULL) {
        return 0;
    }

    while (fgets(line, sizeof(line), status) != NULL) {
        if (sscanf(line, "VmRSS:%lu kB", &value_kb) == 1) {
            fclose(status);
            return (guint64)value_kb * 1024u;
        }
    }

    fclose(status);
#endif
    return 0;
}
