#include <stdio.h>
#include <stdlib.h>
#include "../Serialisation/Arguments.h"

static void test_one_argv_file(const char *path) {
    if(path != NULL) {
        Arguments a;
        int result = make_arguments_path(path, &a);
        if (result == 0) {
            print_arguments(&a);
            arguments_free(&a);
        }
    }
}

int main(int argc, char *argv[]) {
    if(argc < 2) {
        return 1;
    }
    const char *path;
    for (int i = 1; i < argc; i++) {
        path = argv[i];
        test_one_argv_file(path);
        printf("\n");
    }
    return 0;
}