#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <stdint.h>
#include "linux/limits.h"
#include <errno.h>
#include <fcntl.h>
#include "integers.h"
#include <getopt.h>
//#include "Proto.h"

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage:\n  %s [-p PIPES_DIR] -l\n  %s [-p PIPES_DIR] -x TASKID\n  %s [-p PIPES_DIR] -o TASKID\n  %s [-p PIPES_DIR] -e TASKID\n",
        prog, prog, prog, prog);
    exit(EXIT_FAILURE);
}

int main(int argc, char *argv[]) {
    const char *pipes_dir = NULL;
    int opt;
    int mode = 0; // 1=list, 2=times, 3=stdout, 4=stderr
    uint64_t taskid = 0;

    while ((opt = getopt(argc, argv, "p:lx:o:e:")) != -1) {
        switch (opt) {
            case 'p':
                pipes_dir = optarg;
                break;
            case 'l':
                if (mode != 0) usage(argv[0]);
                mode = 1;
                break;
            case 'x':
                if (mode != 0) usage(argv[0]);
                mode = 2;
                taskid = strtoull(optarg, NULL, 10);
                break;
            case 'o':
                if (mode != 0) usage(argv[0]);
                mode = 3;
                taskid = strtoull(optarg, NULL, 10);
                break;
            case 'e':
                if (mode != 0) usage(argv[0]);
                mode = 4;
                taskid = strtoull(optarg, NULL, 10);
                break;
            default:
                usage(argv[0]);
        }
    }

    if (mode == 0) {
        usage(argv[0]);
    }

    char default_pipes_dir[PATH_MAX];
    if (!pipes_dir) {
        const char *user = getenv("USER");
        if (!user) user = "unknown";
        snprintf(default_pipes_dir, sizeof(default_pipes_dir),
                 "/tmp/%s/erraid/pipes", user);
        pipes_dir = default_pipes_dir;
    } 

    return 0;
}