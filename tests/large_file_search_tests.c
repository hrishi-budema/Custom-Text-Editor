#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_FILE_PATH "large_search_test_file.txt"
#define TOTAL_LINES 800000
#define TARGET_LINE_1 300000
#define TARGET_LINE_2 650000
#define CHUNK_LINES 200

#define TARGET_WORD_1 "dwyll"
#define TARGET_WORD_2 "embarass"

typedef struct {
    gboolean found;
    gsize line_number;
    long byte_offset;
    char section[512];
} SearchResult;

static void create_large_test_file(const char *path) {
    FILE *fp = fopen(path, "w");
    g_assert_nonnull(fp);

    for (gsize i = 1; i <= TOTAL_LINES; i++) {
        if (i == TARGET_LINE_1) {
            fprintf(fp,
                    "line %zu: this line contains the first search word: %s\n",
                    i, TARGET_WORD_1);
        } else if (i == TARGET_LINE_2) {
            fprintf(fp,
                    "line %zu: this line contains the second search word: %s\n",
                    i, TARGET_WORD_2);
        } else {
            fprintf(fp,
                    "line %zu: normal filler content for large file loading and search benchmark\n",
                    i);
        }
    }

    fclose(fp);
}

static gsize load_first_chunk_only(const char *path, gsize chunk_lines) {
    FILE *fp = fopen(path, "r");
    g_assert_nonnull(fp);

    char *line = NULL;
    size_t capacity = 0;
    gsize loaded = 0;

    while (loaded < chunk_lines && getline(&line, &capacity, fp) != -1) {
        loaded++;
    }

    free(line);
    fclose(fp);

    return loaded;
}

static SearchResult search_file_from_disk(const char *path, const char *needle) {
    SearchResult result = {0};

    FILE *fp = fopen(path, "r");
    g_assert_nonnull(fp);

    char *line = NULL;
    size_t capacity = 0;
    gsize line_number = 0;

    while (1) {
        long line_start = ftell(fp);
        ssize_t len = getline(&line, &capacity, fp);

        if (len == -1) {
            break;
        }

        line_number++;

        char *match = strstr(line, needle);
        if (match != NULL) {
            result.found = TRUE;
            result.line_number = line_number;
            result.byte_offset = line_start + (long)(match - line);
            g_strlcpy(result.section, line, sizeof(result.section));
            break;
        }
    }

    free(line);
    fclose(fp);

    return result;
}

static void test_large_file_open_first_chunk(void) {
    create_large_test_file(TEST_FILE_PATH);

    GTimer *timer = g_timer_new();
    gsize loaded = load_first_chunk_only(TEST_FILE_PATH, CHUNK_LINES);
    gdouble seconds = g_timer_elapsed(timer, NULL);
    g_timer_destroy(timer);

    g_test_message("loaded first %zu lines out of %d lines in %.6f seconds",
                   loaded, TOTAL_LINES, seconds);

    g_assert_cmpuint(loaded, ==, CHUNK_LINES);
}

static void test_ctrl_f_search_two_words_separately(void) {
    create_large_test_file(TEST_FILE_PATH);

    GTimer *timer1 = g_timer_new();
    SearchResult result1 = search_file_from_disk(TEST_FILE_PATH, TARGET_WORD_1);
    gdouble seconds1 = g_timer_elapsed(timer1, NULL);
    g_timer_destroy(timer1);

    GTimer *timer2 = g_timer_new();
    SearchResult result2 = search_file_from_disk(TEST_FILE_PATH, TARGET_WORD_2);
    gdouble seconds2 = g_timer_elapsed(timer2, NULL);
    g_timer_destroy(timer2);

    g_test_message("Ctrl+F search word 1: \"%s\"", TARGET_WORD_1);
    g_test_message("found: %s", result1.found ? "yes" : "no");
    g_test_message("line number: %zu", result1.line_number);
    g_test_message("byte offset: %ld", result1.byte_offset);
    g_test_message("search time: %.6f seconds", seconds1);
    g_test_message("visible section: %s", result1.section);

    g_test_message("Ctrl+F search word 2: \"%s\"", TARGET_WORD_2);
    g_test_message("found: %s", result2.found ? "yes" : "no");
    g_test_message("line number: %zu", result2.line_number);
    g_test_message("byte offset: %ld", result2.byte_offset);
    g_test_message("search time: %.6f seconds", seconds2);
    g_test_message("visible section: %s", result2.section);

    g_assert_true(result1.found);
    g_assert_true(result2.found);

    g_assert_cmpuint(result1.line_number, ==, TARGET_LINE_1);
    g_assert_cmpuint(result2.line_number, ==, TARGET_LINE_2);
}

static void test_ctrl_f_search_not_found(void) {
    create_large_test_file(TEST_FILE_PATH);

    GTimer *timer = g_timer_new();
    SearchResult result = search_file_from_disk(TEST_FILE_PATH, "this_text_does_not_exist_12345");
    gdouble seconds = g_timer_elapsed(timer, NULL);
    g_timer_destroy(timer);

    g_test_message("not-found search completed in %.6f seconds", seconds);

    g_assert_false(result.found);
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);

    g_test_add_func("/large-file/open-first-200-lines",
                    test_large_file_open_first_chunk);

    g_test_add_func("/large-file/ctrl-f-search/two-separate-words",
                    test_ctrl_f_search_two_words_separately);

    g_test_add_func("/large-file/ctrl-f-search/not-found",
                    test_ctrl_f_search_not_found);

    int status = g_test_run();

    remove(TEST_FILE_PATH);

    return status;
}