#include "String.h"
#include <stdint.h>

typedef struct {
    uint32_t argc;
    String *argv;
} Arguments;

int make_arguments_fd(int fd, Arguments *a);

int make_arguments_path(const char *path, Arguments *a);

void arguments_free(Arguments *a);

void print_arguments(const Arguments *a);