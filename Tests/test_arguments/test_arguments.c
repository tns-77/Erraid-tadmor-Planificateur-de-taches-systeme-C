#include "../../src/Serialisation/Arguments.h"
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <string.h>

static void test_one_argv_file(const char *path) {
    if(path != NULL) {
        arguments a;
        int result = make_arguments_path(path, &a);
        if (result == 0) {
            print_arguments(&a);
            arguments_free(&a);
        }
    }
}

static void test_all_argv_files(const char *dirpath) {
    DIR *dir = opendir(dirpath);
    if (dir == NULL) {
        perror("opendir");
        return;
    }
    struct dirent *entry;
    char path[512];
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        snprintf(path, sizeof(path), "%s/%s", dirpath, entry->d_name);
        test_one_argv_file(path);
        printf("\n");
    }
    closedir(dir);
}

int main(int argc, char *argv[]) {
    if(argc < 2) {
        return 1;
    }
    const char *path;
    for (int i = 1; i < argc; i++) {
        path = argv[i];
        printf("=== Dossier : %s ===\n", path);
        test_all_argv_files(path);
    }
    return 0;
}