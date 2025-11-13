#include "Arguments.h"
#include <unistd.h>
#include <endian.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>  
#include <fcntl.h>

int make_arguments_fd(int fd, Arguments *a) {
    if (a == NULL) {
        perror ("argument NULL");
        return -1;
    }
    a->argc = 0;
    a->argv = NULL;
    uint32_t be_argc;
    int rd = read(fd, &be_argc, sizeof(be_argc));
    if(rd < 0) {
        perror("read");
        return -1;
    } else if (rd != sizeof(be_argc)) {
        return -1;
    }
    uint32_t argc = be32toh(be_argc);
    if (argc == 0) {
        return -1;
    }
    String *argv = malloc (argc * sizeof(String));
    if(argv == NULL) {
        perror("malloc");
        return -1;
    }
    for (int i = 0; i < argc; i++) {
        String s = deserialize_string(fd);
        argv[i] = s;
    }
    if(argv[0].length == 0) {
        free(argv);
        return -1;
    }
    a->argc = argc;
    a->argv = argv;
    return 0;
}

int make_arguments_path(const char *path, Arguments *a) {
    if(path == NULL) {
        return -1;
    }
    int fd = open(path, O_RDONLY);
    if(fd < 0) {
        perror("open");
        return -1;
    }
    int ret = make_arguments_fd(fd, a);
    if (close(fd) < 0) {
        perror("close");
    }
    return ret;
}

void arguments_free(Arguments *a) {
    if(a != NULL) {
        free(a->argv);
        a->argc = 0;
        a->argv = NULL;
    }
}

void print_arguments(const Arguments *a) {
    if (a != NULL) {
        printf("argc : %u\n", a->argc);
        for (int i = 0; i < a->argc; i++) {
            printf("argv[%i] : %s\n", i, (char *) (a->argv[i]).data);
        }
    }
}