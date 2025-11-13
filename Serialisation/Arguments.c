#include "Arguments.h"

int make_arguments_fd(int fd, Arguments *a) {
    if (a == NULL) {
        return 1;
    }
    a->argc = 0;
    a->argv = NULL;
    uint32_t argc = 0;
    while (argc > 0) {
        argc = read(fd, 4);
        if(ar)
    }
}