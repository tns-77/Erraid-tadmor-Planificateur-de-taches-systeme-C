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
#include "../erraid/Task.h"
#include <getopt.h>
#include <inttypes.h>

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage:\n  %s [-p PIPES_DIR] -l\n  %s [-p PIPES_DIR] -x TASKID\n  %s [-p PIPES_DIR] -o TASKID\n  %s [-p PIPES_DIR] -e TASKID\n",
        prog, prog, prog, prog);
}

static void print_error_reply(const reply *rep) {
    if (!rep) return;

    if (rep->err_data.errcode == ERRCODE_NF) {
        fprintf(stderr, "NF\n");
    } else if (rep->err_data.errcode == ERRCODE_NR) {
        fprintf(stderr, "NR\n");
    } else {
        fprintf(stderr, "ER\n");
    }
}


static void print_output_string(const String *s) {
    if (!s || s->length == 0 || s->data == NULL) {
        return;
    }
    fwrite(s->data, 1, s->length, stdout);
}


static char *ranges_from_bits(int max, int (*is_set)(int i, void *ctx), void *ctx) {
    // buffer large : suffisant pour minutes (0-59)
    char buf[256];
    buf[0] = '\0';
    int first_out = 1;

    int i = 0;
    while (i < max) {
        if (!is_set(i, ctx)) { i++; continue; }

        int start = i;
        int end = i;
        while (end + 1 < max && is_set(end + 1, ctx)) end++;

        char tmp[32];
        if (start == end) {
            snprintf(tmp, sizeof(tmp), "%s%d", first_out ? "" : ",", start);
        } else {
            snprintf(tmp, sizeof(tmp), "%s%d-%d", first_out ? "" : ",", start, end);
        }
        strncat(buf, tmp, sizeof(buf) - strlen(buf) - 1);
        first_out = 0;

        i = end + 1;
    }

    if (buf[0] == '\0') return strdup("-"); // aucun bit
    return strdup(buf);
}

/* --- minutes (0..59) --- */
static int is_set_60(int i, void *ctx) {
    uint64_t bits = *(uint64_t *)ctx;
    return ((bits >> i) & 1ULL) != 0;
}
static char *bitset_to_list_60(uint64_t bits) {
    uint64_t mask = (1ULL << 60) - 1;
    bits &= mask;
    if (bits == 0) return strdup("-");
    if (bits == mask) return strdup("*");
    return ranges_from_bits(60, is_set_60, &bits);
}

/* --- hours (0..23) --- */
static int is_set_24(int i, void *ctx) {
    uint32_t bits = *(uint32_t *)ctx;
    return ((bits >> i) & 1U) != 0;
}
static char *bitset_to_list_24(uint32_t bits) {
    uint32_t mask = (1U << 24) - 1;
    bits &= mask;
    if (bits == 0) return strdup("-");
    if (bits == mask) return strdup("*");
    return ranges_from_bits(24, is_set_24, &bits);
}

/* --- days (0..6) --- */
static int is_set_7(int i, void *ctx) {
    uint8_t bits = *(uint8_t *)ctx;
    return ((bits >> i) & 1U) != 0;
}
static char *bitset_to_list_7(uint8_t bits) {
    uint8_t mask = 0x7F;
    bits &= mask;
    if (bits == 0) return strdup("-");
    if (bits == mask) return strdup("*");
    return ranges_from_bits(7, is_set_7, &bits);
}


static void timing_to_cron3(const timing *t, char **out_min, char **out_hour, char **out_day) {
    if (!t) {
        *out_min  = strdup("-");
        *out_hour = strdup("-");
        *out_day  = strdup("-");
        return;
    }
    *out_min  = bitset_to_list_60(t->minutes);
    *out_hour = bitset_to_list_24(t->hours);
    *out_day  = bitset_to_list_7(t->daysOfWeek);
}

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} sbuf;

static int sbuf_init(sbuf *b) {
    b->cap = 256;
    b->len = 0;
    b->data = malloc(b->cap);
    if (!b->data) return -1;
    b->data[0] = '\0';
    return 0;
}

static int sbuf_reserve(sbuf *b, size_t extra) {
    if (b->len + extra + 1 <= b->cap) return 0;
    size_t newcap = b->cap;
    while (newcap < b->len + extra + 1) newcap *= 2;
    char *p = realloc(b->data, newcap);
    if (!p) return -1;
    b->data = p;
    b->cap = newcap;
    return 0;
}

static int sbuf_append(sbuf *b, const char *s) {
    size_t n = strlen(s);
    if (sbuf_reserve(b, n) < 0) return -1;
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return 0;
}

static int needs_quotes(const char *s) {
    for (const char *p = s; *p; p++) {
        if (*p == ' ' || *p == '\t' || *p == '\n') return 1;
    }
    return 0;
}

static int sbuf_append_quoted(sbuf *b, const char *s) {
    if (!needs_quotes(s)) return sbuf_append(b, s);

    if (sbuf_append(b, "\"") < 0) return -1;
    for (const char *p = s; *p; p++) {
        if (*p == '"') {
            if (sbuf_append(b, "\\\"") < 0) return -1;
        } else {
            char c[2] = {*p, '\0'};
            if (sbuf_append(b, c) < 0) return -1;
        }
    }
    return sbuf_append(b, "\"");
}

static char *sbuf_steal(sbuf *b) {
    char *p = b->data;
    b->data = NULL;
    b->len = b->cap = 0;
    return p;
}

static int is_simple_cmd(const command *c) {
    return (c != NULL) && (c->type == TYPE_SIMPLE);
}

static int build_cmdline_rec(const command *cmd, sbuf *b, int is_root) {
    if (!cmd) {
        return -1;
    }

    if (cmd->type == TYPE_SIMPLE) {
        for (uint32_t i = 0; i < cmd->args.argc; i++) {
            if (!cmd->args.argv || !cmd->args.argv[i] || !cmd->args.argv[i]->data) { 
                continue;
            }
            const char *arg = (const char *)cmd->args.argv[i]->data;
            if (i > 0) {
                sbuf_append(b, " ");
            }
            if (sbuf_append_quoted(b, arg) < 0) {
                return -1;
            }
        }
        return 0;
    }

    if (!is_root) sbuf_append(b, "( ");

    if ((cmd->nb_cmds == 0) || !cmd->cmds) {
        if (!is_root) sbuf_append(b, " )");
        return -1;
    }

    switch (cmd->type) {
        case TYPE_SEQUENCE: {
            for (uint32_t i = 0; i < cmd->nb_cmds; i++) {
                if (i > 0) {
                    sbuf_append(b, " ; ");
                }
                if (build_cmdline_rec(&cmd->cmds[i], b, 0) < 0) {
                    return -1;
                }
            }
            break;
        }

        case TYPE_PIPELINE:
            sbuf_append(b, "<pipeline>");
            break;

        case TYPE_IF: {
            if (cmd->nb_cmds != 2 && cmd->nb_cmds != 3) {
                return -1;
            }
            sbuf_append(b, "if ");
            if (build_cmdline_rec(&cmd->cmds[0], b, 0) < 0) {
                return -1;
            }
            if (is_simple_cmd(&cmd->cmds[0])) {
                sbuf_append(b, " ;");
            }
            sbuf_append(b, " then ");
            if (build_cmdline_rec(&cmd->cmds[1], b, 0) < 0) {
                return -1;
            }
            if (cmd->nb_cmds == 3) {
                if (is_simple_cmd(&cmd->cmds[1])) {
                    sbuf_append(b, " ;");
                }
                sbuf_append(b, " else ");
                if (build_cmdline_rec(&cmd->cmds[2], b, 0) < 0) {
                    return -1;
                }
                if (is_simple_cmd(&cmd->cmds[2])) {
                    sbuf_append(b, " ;");
                }
            } else {
                if (is_simple_cmd(&cmd->cmds[1])) {
                    sbuf_append(b, " ;");
                }
            }
            sbuf_append(b, " fi");
            break;
        }

        default:
            sbuf_append(b, "<complex-command>");
            break;
    }
    
    if (!is_root) sbuf_append(b, " )");
    return 0;
}


static char *command_to_cmdline(const command *cmd) {
    sbuf b;
    if (sbuf_init(&b) < 0) return NULL;
    if (build_cmdline_rec(cmd, &b, 1) < 0) {
        free(b.data);
        return NULL;
    }
    return sbuf_steal(&b);
}


static void print_times_exitcodes(const reply *rep) {
    for (uint32_t i = 0; i < rep->ok_data.nb_runs; i++) {
        const task_run_wrapper *r = &rep->ok_data.runs[i];

        time_t tt = (time_t)r->time;
        struct tm tm;
        if (!localtime_r(&tt, &tm)) continue;

        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);

        printf("%s %u\n", buf, (unsigned)r->exitcode);
    }
}

static void print_list(const reply *rep) {
    for (uint32_t i = 0; i < rep->ok_data.nb_tasks; i++) {
        const task *t = &rep->ok_data.tasks[i];

        char *min = NULL, *hour = NULL, *day = NULL;
        timing_to_cron3(t->timing, &min, &hour, &day);

        char *cmdline = command_to_cmdline(t->cmd);
        if (!cmdline) cmdline = strdup("<invalid-command>");

        printf("%" PRIu64 ": %s %s %s %s\n", t->id, min, hour, day, cmdline);

        free(min);
        free(hour);
        free(day);
        free(cmdline);
    }
}

static void print_reply(uint16_t opcode, const reply *rep) {
    if (!rep) return;

    if (rep->anstype == ANSTYPE_ER) {
        print_error_reply(rep);
        return;
    }

    switch (opcode) {
        case OPCODE_LIST:
            print_list(rep);
            break;

        case OPCODE_TIMES:
            print_times_exitcodes(rep);
            break;

        case OPCODE_STDOUT:
        case OPCODE_STDERR:
            print_output_string(&rep->ok_data.output);
            break;

        case OPCODE_REMOVE:
        case OPCODE_TERMINATE:
            printf("OK\n");
            break;

        case OPCODE_CREATE:
        case OPCODE_COMBINE:
            printf("OK\n");
            break;

        default:
            printf("OK\n");
            break;
    }
}

static int open_pipes(const char *pipes_dir, int *req, int *rep) {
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

    *req = req_fd;
    *rep = rep_fd;

    return 0;
}

static int send_request(uint16_t opcode, int req_fd, uint64_t taskid) {
    write_uint16(req_fd, opcode);
    if (opcode == OPCODE_TIMES || opcode == OPCODE_STDOUT || opcode == OPCODE_STDERR) {
            write_uint64(req_fd, taskid);
    } else if (opcode != OPCODE_LIST) {
            fprintf(stderr, "Opcode inconnu\n");
            return -1;
    }
    return 0;
}

static reply *read_reply(uint16_t opcode, int rep_fd) {
    reply *rep = calloc(1, sizeof(reply));
    if(rep == NULL) {
        perror("malloc");
        return NULL;
    }

    rep->anstype = read_uint16(rep_fd);

    if (rep->anstype == ANSTYPE_ER) {
        rep->err_data.errcode = read_uint16(rep_fd);
        if (rep->err_data.errcode == ERRCODE_NF) {
            fprintf(stderr, "tâche non trouvée\n");
        } else if (rep->err_data.errcode == ERRCODE_NR) {
            fprintf(stderr, "tâche jamais exécutée\n");
        } else {
            fprintf(stderr, "Erreur inconnue (code=0x%04x)\n", rep->err_data.errcode);
        }
        return rep;
    } else if (rep->anstype == ANSTYPE_OK) {
        switch (opcode) {
            case OPCODE_LIST: {
                uint32_t n = read_uint32(rep_fd);
                if(n > 0xFFFFFFFFu) {
                    rep->anstype = ANSTYPE_ER;
                    rep->err_data.errcode = 0xFFFF;
                    free_reply(rep);
                    return NULL;
                }
                rep->ok_data.nb_tasks = n;
                rep->ok_data.tasks = malloc(n * sizeof(task));
                if(rep->ok_data.tasks == NULL) {
                    perror("malloc");
                    rep->anstype = ANSTYPE_ER;
                    rep->err_data.errcode = 0xFFFF;
                    free_reply(rep);
                    return NULL;
                }
                for(uint64_t i = 0; i < n; i++) {
                    rep->ok_data.tasks[i].id = read_uint64(rep_fd);
                    rep->ok_data.tasks[i].timing = malloc(sizeof(timing));
                    if(rep->ok_data.tasks[i].timing == NULL) {
                        perror("malloc");
                        rep->anstype = ANSTYPE_ER;
                        rep->err_data.errcode = 0xFFFF;
                        free_reply(rep);
                        return NULL;
                    }
                    if(read_timing(rep_fd, rep->ok_data.tasks[i].timing) < 0) {
                        fprintf(stderr, "read_timing fail\n");
                        rep->anstype = ANSTYPE_ER;
                        rep->err_data.errcode = 0xFFFF;
                        free_reply(rep);
                        return NULL;
                    }
                    rep->ok_data.tasks[i].cmd = malloc(sizeof(command));
                    if(rep->ok_data.tasks[i].cmd == NULL) {
                        perror("malloc");
                        rep->anstype = ANSTYPE_ER;
                        rep->err_data.errcode = 0xFFFF;
                        free_reply(rep);
                        return NULL;
                    }
                    if (deserialize_command(rep_fd, rep->ok_data.tasks[i].cmd) < 0) {
                        fprintf(stderr, "deserialize_command fail\n");
                        rep->anstype = ANSTYPE_ER;
                        rep->err_data.errcode = 0xFFFF;
                        free_reply(rep);
                        return NULL;
                    }
                }
                break;
            } 
            case OPCODE_TIMES: { 
                rep->ok_data.nb_runs = read_uint32(rep_fd);
                uint32_t n = rep->ok_data.nb_runs;
                rep->ok_data.runs = malloc(n * sizeof(task_run_wrapper));
                if(rep->ok_data.runs == NULL) {
                    perror("malloc");
                    rep->anstype = ANSTYPE_ER;
                    rep->err_data.errcode = 0xFFFF;
                    free_reply(rep);
                    return NULL;
                }
                for(uint32_t i = 0; i < n; i++) {
                    rep->ok_data.runs[i].time = read_uint64(rep_fd);
                    rep->ok_data.runs[i].exitcode = read_uint16(rep_fd);
                }
                break;
            }
            case OPCODE_STDOUT:
            case OPCODE_STDERR: {
                uint32_t length = read_uint32(rep_fd);
                rep->ok_data.output.length = length;
                rep->ok_data.output.data = NULL;
                if(length > 0) {
                    rep->ok_data.output.data = malloc(length);
                    if(rep->ok_data.output.data == NULL) {
                        perror("malloc");
                        rep->anstype = ANSTYPE_ER;
                        rep->err_data.errcode = 0xFFFF;
                        free_reply(rep);
                        return NULL;
                    }
                    uint32_t got = 0;
                    while(got < length) {
                        ssize_t r = read(rep_fd, rep->ok_data.output.data + got, length - got);
                        if(r <= 0) {
                            if(r < 0) {
                                perror("read");
                            }
                            break;
                        }
                        got += (uint32_t)r;
                    }
                    rep->ok_data.output.length = got;
                }
                break;
            }
            default : 
                fprintf(stderr, "Opcode non géré\n");
                break;
        }
    }
    return rep;
}

int main(int argc, char *argv[]) {
    const char *pipes_dir = NULL;
    int opt;
    int mode = 0; // 1=list, 2=times, 3=stdout, 4=stderr
    uint16_t opcode = 0;
    uint64_t taskid = 0;

    while ((opt = getopt(argc, argv, "p:lx:o:e:")) != -1) {
        switch (opt) {
            case 'p':
                pipes_dir = optarg;
                break;
            case 'l':
                if (mode != 0 || opcode != 0) {
                    usage(argv[0]);
                    return -1;
                }
                mode = 1;
                opcode = OPCODE_LIST;
                break;
            case 'x':
                if (mode != 0 || opcode != 0) {
                    usage(argv[0]);
                    return -1;
                }
                mode = 2;
                taskid = strtoull(optarg, NULL, 10);
                opcode = OPCODE_TIMES;
                break;
            case 'o':
                if (mode != 0 || opcode != 0) {
                    usage(argv[0]);
                    return -1;
                }
                mode = 3;
                taskid = strtoull(optarg, NULL, 10);
                opcode = OPCODE_STDOUT;
                break;
            case 'e':
                if (mode != 0 || opcode != 0) {
                    usage(argv[0]);
                    return -1;
                }
                mode = 4;
                taskid = strtoull(optarg, NULL, 10);
                opcode = OPCODE_STDERR;
                break;
            default:
                usage(argv[0]);
                return -1;
        }
    }

    if (mode == 0 || opcode == 0) {
        usage(argv[0]);
        return -1;
    }

    char default_pipes_dir[PATH_MAX];
    if (!pipes_dir) {
        snprintf(default_pipes_dir, sizeof(default_pipes_dir), "pipes");
        pipes_dir = default_pipes_dir;
    }

    int req_fd;
    int rep_fd;

    if(open_pipes(pipes_dir, &req_fd, &rep_fd) < 0) {
        perror("open pipes");
        return -1;
    }

    if(send_request(opcode, req_fd, taskid) < 0) {
        fprintf(stderr, "send_request fail\n");
        close(req_fd);
        close(rep_fd);
        return -1;
    }

    int exit_code = 0;

    reply *rep = read_reply(opcode, rep_fd);
    if(rep == NULL) {
        fprintf(stderr, "read_reply fail\n");
        close(req_fd);
        close(rep_fd);
        return 1;
    }

    print_reply(opcode, rep);

    if (rep->anstype == ANSTYPE_ER) exit_code = 1;
    
    free_reply(rep);

    close(req_fd);
    close(rep_fd);

    return exit_code;
}
