#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TEST_FILE_PATH "test_saved_file.txt"
#define TEST_CONTENT "Hello from custom text editor test.\nThis file was created, written, saved, and verified.\n"

static void test_create_write_save_file(void)
{
    FILE *fp = fopen(TEST_FILE_PATH, "w");
    g_assert_nonnull(fp);

    size_t written = fwrite(TEST_CONTENT, 1, strlen(TEST_CONTENT), fp);
    fclose(fp);

    g_assert_cmpuint(written, ==, strlen(TEST_CONTENT));

    g_assert_true(access(TEST_FILE_PATH, F_OK) == 0);
}

static void test_reopen_and_verify_content(void)
{
    FILE *fp = fopen(TEST_FILE_PATH, "r");
    g_assert_nonnull(fp);

    char buffer[512];
    size_t read_bytes = fread(buffer, 1, sizeof(buffer) - 1, fp);
    fclose(fp);

    buffer[read_bytes] = '\0';

    g_assert_cmpstr(buffer, ==, TEST_CONTENT);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    g_test_add_func("/file-io/create-write-save",
                    test_create_write_save_file);

    g_test_add_func("/file-io/reopen-verify-content",
                    test_reopen_and_verify_content);

    int status = g_test_run();

    remove(TEST_FILE_PATH);

    return status;
}