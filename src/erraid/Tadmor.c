#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <time.h>
#include <linux/limits.h>
#include "Protocole.h"   // OPCODE_*, ANSTYPE_*, ERRCODE_*, reply, task_run_wrapper
#include "Task.h"        // task (id, cmd*, timing*)
#include "Timing.h"      // timing
#include "Command.h"     // command, TYPE_SIMPLE, TYPE_SEQUENCE


static void usage(const char *prog) {
    fprintf(stderr,
        "Usage:\n"
        "  %s [-p PIPES_DIR] -l\n"
        "  %s [-p PIPES_DIR] -x TASKID\n"
        "  %s [-p PIPES_DIR] -o TASKID\n"
        "  %s [-p PIPES_DIR] -e TASKID\n",
        prog, prog, prog, prog);
    exit(EXIT_FAILURE);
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


static char *bitset_to_list_60(uint64_t bits) {
    uint64_t mask = (1ULL << 60) - 1;
    bits &= mask;

    if (bits == 0)    return strdup("-");
    if (bits == mask) return strdup("*");

    char buf[256];
    buf[0] = '\0';
    int first = 1;

    for (int i = 0; i < 60; i++) {
        if ((bits >> i) & 1ULL) {
            char tmp[8];
            snprintf(tmp, sizeof(tmp), "%s%d", first ? "" : ",", i);
            strncat(buf, tmp, sizeof(buf) - strlen(buf) - 1);
            first = 0;
        }
    }
    return strdup(buf);
}

static char *bitset_to_list_24(uint32_t bits) {
    uint32_t mask = (1U << 24) - 1;
    bits &= mask;

    if (bits == 0)    return strdup("-");
    if (bits == mask) return strdup("*");

    char buf[128];
    buf[0] = '\0';
    int first = 1;

    for (int i = 0; i < 24; i++) {
        if ((bits >> i) & 1U) {
            char tmp[8];
            snprintf(tmp, sizeof(tmp), "%s%d", first ? "" : ",", i);
            strncat(buf, tmp, sizeof(buf) - strlen(buf) - 1);
            first = 0;
        }
    }
    return strdup(buf);
}

static char *bitset_to_list_7(uint8_t bits) {
    uint8_t mask = 0x7F;
    bits &= mask;

    if (bits == 0)    return strdup("-");
    if (bits == mask) return strdup("*");

    char buf[64];
    buf[0] = '\0';
    int first = 1;

    for (int i = 0; i < 7; i++) {
        if ((bits >> i) & 1U) {
            char tmp[8];
            snprintf(tmp, sizeof(tmp), "%s%d", first ? "" : ",", i);
            strncat(buf, tmp, sizeof(buf) - strlen(buf) - 1);
            first = 0;
        }
    }
    return strdup(buf);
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

static int build_cmdline_rec(const command *cmd, sbuf *b) {
    if (!cmd) return -1;

    if (cmd->type == TYPE_SIMPLE) {
        for (uint32_t i = 0; i < cmd->args.argc; i++) {
            if (!cmd->args.argv || !cmd->args.argv[i] || !cmd->args.argv[i]->data) continue;
            const char *arg = (const char *)cmd->args.argv[i]->data;
            if (i > 0) sbuf_append(b, " ");
            if (sbuf_append_quoted(b, arg) < 0) return -1;
        }
        return 0;
    }

    if (cmd->type == TYPE_SEQUENCE) {
        sbuf_append(b, "(");
        for (uint32_t i = 0; i < cmd->nb_cmds; i++) {
            if (i > 0) sbuf_append(b, "; ");
            if (build_cmdline_rec(&cmd->cmds[i], b) < 0) return -1;
        }
        sbuf_append(b, ")");
        return 0;
    }

    /* jalon 2: normalement pas besoin (pipeline/if plus tard) */
    sbuf_append(b, "<complex-command>");
    return 0;
}

static char *command_to_cmdline(const command *cmd) {
    sbuf b;
    if (sbuf_init(&b) < 0) return NULL;
    if (build_cmdline_rec(cmd, &b) < 0) {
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

    if (mode == 0) usage(argv[0]);

    char default_pipes_dir[PATH_MAX];
    if (!pipes_dir) {
        const char *user = getenv("USER");
        if (!user) user = "unknown";
        snprintf(default_pipes_dir, sizeof(default_pipes_dir),
                 "/tmp/%s/erraid/pipes", user);
        pipes_dir = default_pipes_dir;
    }

    uint16_t opcode = 0;
    switch (mode) {
        case 1: opcode = OPCODE_LIST;   break;
        case 2: opcode = OPCODE_TIMES;  break;
        case 3: opcode = OPCODE_STDOUT; break;
        case 4: opcode = OPCODE_STDERR; break;
        default: usage(argv[0]);
    }

    (void)pipes_dir; // tu l'utiliseras pour ouvrir request/reply pipes
    (void)taskid;    // tu l'utiliseras dans la requête

    /* ==========================================================
       ICI : tu fais la partie communication (pipes)
       - construire la requête selon opcode (+ taskid si besoin)
       - lire la réponse et construire reply *rep
       - puis:
            print_reply(opcode, rep);
            free_reply(rep); // rep doit être malloc() !
       ========================================================== */

    /* Pour l’instant, placeholder (à remplacer par ton vrai code) */
    reply *rep = calloc(1, sizeof(reply));
    if (!rep) return 1;

    /* Exemple minimal: rep vide => ça imprimera rien/OK selon opcode.
       Remplace par ton remplissage réel. */
    rep->anstype = ANSTYPE_OK;

    print_reply(opcode, rep);
    free_reply(rep);

    return 0;
}
