#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <stdint.h>
#include <linux/limits.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include "../erraid/Protocole.h"
#include "../Serialisation/Timing.h"
#include "../Serialisation/Command.h"
#include "../Serialisation/String.h"
#include "../Serialisation/integers.h"
#include <getopt.h>

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage:\n  %s [-p PIPES_DIR] -l\n  %s [-p PIPES_DIR] -x TASKID\n  %s [-p PIPES_DIR] -o TASKID\n  %s [-p PIPES_DIR] -e TASKID\n",
        prog, prog, prog, prog);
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
                if (mode != 0) {
                    usage(argv[0]);
                    return -1;
                }
                mode = 1;
                break;
            case 'x':
                if (mode != 0) {
                    usage(argv[0]);
                    return -1;
                }
                mode = 2;
                taskid = strtoull(optarg, NULL, 10);
                break;
            case 'o':
                if (mode != 0) {
                    usage(argv[0]);
                    return -1;
                }
                mode = 3;
                taskid = strtoull(optarg, NULL, 10);
                break;
            case 'e':
                if (mode != 0) {
                    usage(argv[0]);
                    return -1;
                }
                mode = 4;
                taskid = strtoull(optarg, NULL, 10);
                break;
            default:
                usage(argv[0]);
                return -1;
        }
    }

    if (mode == 0) {
        usage(argv[0]);
        return -1;
    }

    char default_pipes_dir[PATH_MAX];
    if (!pipes_dir) {
        const char *user = getenv("USER");
        if (!user) user = "unknown";
        snprintf(default_pipes_dir, sizeof(default_pipes_dir),
                 "/tmp/%s/erraid/pipes", user);
        pipes_dir = default_pipes_dir;
    } 

    char req_path[PATH_MAX];
    char rep_path[PATH_MAX];

    snprintf(req_path, sizeof(req_path), "%s/%s", pipes_dir, "erraid-request-pipe");
    snprintf(rep_path, sizeof(rep_path), "%s/%s", pipes_dir, "erraid-reply-pipe");

    int req_fd = open(req_path, O_WRONLY);
    if (req_fd < 0) {
        perror("open request pipe");
        return -1;
    }

    int rep_fd = open(rep_path, O_RDONLY);
    if (rep_fd < 0) {
        perror("open reply pipe");
        close(req_fd);
        return -1;
    }

    switch (mode) {
        case 1:
            write_uint16(req_fd, OPCODE_LIST);
            break;

        case 2:
            write_uint16(req_fd, OPCODE_TIMES);
            write_uint64(req_fd, taskid);
            break;

        case 3:
            write_uint16(req_fd, OPCODE_STDOUT);
            write_uint64(req_fd, taskid);
            break;

        case 4:
            write_uint16(req_fd, OPCODE_STDERR);
            write_uint64(req_fd, taskid);
            break;

        default:
            fprintf(stderr, "Mode inconnu\n");
            return -1;
    }

    uint16_t anstype = read_uint16(rep_fd);

    if (anstype == ANSTYPE_ER) {
        uint16_t errcode = read_uint16(rep_fd);
        if (errcode == ERRCODE_NF) {
            fprintf(stderr, "Erreur : tâche non trouvée\n");
        } else if (errcode == ERRCODE_NR) {
            fprintf(stderr, "Erreur : tâche jamais exécutée\n");
        } else {
            fprintf(stderr, "Erreur inconnue (code=0x%04x)\n", errcode);
        }
        return EXIT_FAILURE;
    } else if (anstype == ANSTYPE_OK) {
        switch (mode) {
            case 1:
                // traiter LIST
                break;
            case 2:
                // traiter TIMES
                break;
            case 3:
            case 4:
                // traiter STDOUT / STDERR
                break;
        }
    }

    close(req_fd);
    close(rep_fd);

    return 0;
}