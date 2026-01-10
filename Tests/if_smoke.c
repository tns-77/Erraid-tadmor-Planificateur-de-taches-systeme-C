#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "Exec_command.h"   // run_command_if_complexe
#include "Command.h"        // command, TYPE_SIMPLE/TYPE_IF
#include "Arguments.h"      // arguments, arguments_free (si dispo)
#include "String.h"         // String, free_string (si dispo)

/*
  Mets CASE à 1 ou 2 :

  CASE 1 : IF sans else, condition réussit -> THEN doit s'exécuter
  CASE 2 : IF avec else, condition échoue -> ELSE doit s'exécuter
*/
#define CASE 3

// Helpers pour fabriquer des String compatibles avec votre struct
static String *mk_string(const char *s) {
    String *st = malloc(sizeof(*st));
    if (!st) { perror("malloc"); exit(1); }
    st->length = (uint32_t)strlen(s);
    st->data = (uint8_t *)strdup(s);
    if (!st->data) { perror("strdup"); exit(1); }
    return st;
}

static void free_string_local(String *s) {
    if (!s) return;
    free(s->data);
    free(s);
}

static command mk_simple_argv(int argc, const char **argv) {
    command c;
    memset(&c, 0, sizeof(c));
    c.type = TYPE_SIMPLE;

    c.args.argc = (uint32_t)argc;
    c.args.argv = calloc((size_t)argc, sizeof(String *));
    if (!c.args.argv) { perror("calloc"); exit(1); }

    for (int i = 0; i < argc; i++) {
        c.args.argv[i] = mk_string(argv[i]);
    }
    return c;
}

static command mk_simple_sh_exit(int code) {
    // sh -c "exit X"
    char buf[64];
    snprintf(buf, sizeof(buf), "exit %d", code);
    const char *argv[] = {"sh", "-c", buf};
    return mk_simple_argv(3, argv);
}

static command mk_simple_echo(const char *msg) {
    const char *argv[] = {"echo", msg};
    return mk_simple_argv(2, argv);
}

static command mk_simple_sh_writefile(const char *path, const char *text) {
    // sh -c "printf 'text\n' > path"
    char buf[256];
    // attention: pour un test, on reste simple : pas de quotes compliquées
    snprintf(buf, sizeof(buf), "printf '%s\\n' > %s", text, path);
    const char *argv[] = {"sh", "-c", buf};
    return mk_simple_argv(3, argv);
}

static void free_command_local(command *c) {
    if (!c) return;
    if (c->type == TYPE_SIMPLE) {
        if (c->args.argv) {
            for (uint32_t i = 0; i < c->args.argc; i++) {
                free_string_local(c->args.argv[i]);
            }
            free(c->args.argv);
        }
        c->args.argv = NULL;
        c->args.argc = 0;
    } else {
        if (c->cmds) {
            for (uint32_t i = 0; i < c->nb_cmds; i++) {
                free_command_local(&c->cmds[i]);
            }
            free(c->cmds);
        }
        c->cmds = NULL;
        c->nb_cmds = 0;
    }
}

// petite aide : lire un fichier (si existe) et vérifier qu'il contient/contient pas une substring
static int file_contains(const char *path, const char *needle) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf)-1, f);
    buf[n] = '\0';
    fclose(f);
    return strstr(buf, needle) != NULL;
}

int main(void) {
    const char *OUT = "/tmp/if_out.txt";
    const char *ERR = "/tmp/if_err.txt";
    const char *SIDE = "/tmp/if_side.txt";

    // Nettoyage
    remove(OUT);
    remove(ERR);
    remove(SIDE);

    command ifcmd;
    memset(&ifcmd, 0, sizeof(ifcmd));
    ifcmd.type = TYPE_IF;

#if CASE == 1
    // --- CASE 1 : IF sans else, condition réussit ---
    // if (exit 0) then (write OUT + sentinel ELSE) fi
    ifcmd.nb_cmds = 2;
    ifcmd.cmds = calloc(ifcmd.nb_cmds, sizeof(command));
    if (!ifcmd.cmds) { perror("calloc"); exit(1); }

    // cond = exit 0
    ifcmd.cmds[0] = mk_simple_sh_exit(0);

    // then = écrit THEN_OK dans OUT, et écrit aussi un "SENTINEL" dans SIDE pour prouver qu'il s'est passé quelque chose
    // (le SIDE est utile si OUT/ERR sont redirigés)
    // NB: on teste plutôt via OUT directement, mais SIDE peut aider en debug.
    {
        // then : sh -c "printf 'THEN_OK\n' > /tmp/if_out.txt ; printf 'THEN_SIDE\n' > /tmp/if_side.txt"
        char buf[512];
        snprintf(buf, sizeof(buf),
                 "printf 'THEN_OK\\n' > %s ; printf 'THEN_SIDE\\n' > %s", OUT, SIDE);
        const char *argv[] = {"sh", "-c", buf};
        ifcmd.cmds[1] = mk_simple_argv(3, argv);
    }

#elif CASE == 2
    // --- CASE 2 : IF avec else, condition échoue ---
    // if (exit 7) then (write THEN_SHOULD_NOT) else (write ELSE_OK) fi
    ifcmd.nb_cmds = 3;
    ifcmd.cmds = calloc(ifcmd.nb_cmds, sizeof(command));
    if (!ifcmd.cmds) { perror("calloc"); exit(1); }

    // cond = exit 7
    ifcmd.cmds[0] = mk_simple_sh_exit(7);

    // then = écrit un truc qui ne doit PAS apparaître (si ça apparaît, bug)
    ifcmd.cmds[1] = mk_simple_sh_writefile(OUT, "THEN_SHOULD_NOT");

    // else : écrit ELSE_OK dans OUT + écrit ELSE_SIDE dans SIDE
    {
        char buf[512];
        snprintf(buf, sizeof(buf),
                "printf 'ELSE_OK\\n' > %s ; printf 'ELSE_SIDE\\n' > %s", OUT, SIDE);
        const char *argv[] = {"sh", "-c", buf};
        ifcmd.cmds[2] = mk_simple_argv(3, argv);
    }
#elif CASE == 3
    // --- CASE 3 : IF avec else, condition réussit ---
    // if (exit 0) then (write THEN_OK + THEN_SIDE) else (write ELSE_OK + ELSE_SIDE) fi
    ifcmd.nb_cmds = 3;
    ifcmd.cmds = calloc(ifcmd.nb_cmds, sizeof(command));
    if (!ifcmd.cmds) { perror("calloc"); exit(1); }

    // cond = exit 0
    ifcmd.cmds[0] = mk_simple_sh_exit(0);

    // then : écrit THEN_OK dans OUT et THEN_SIDE dans SIDE
    {
        char buf[512];
        snprintf(buf, sizeof(buf),
                 "printf 'THEN_OK\\n' > %s ; printf 'THEN_SIDE\\n' > %s", OUT, SIDE);
        const char *argv[] = {"sh", "-c", buf};
        ifcmd.cmds[1] = mk_simple_argv(3, argv);
    }

    // else : écrit ELSE_OK dans OUT et ELSE_SIDE dans SIDE (ne doit PAS arriver)
    {
        char buf[512];
        snprintf(buf, sizeof(buf),
                 "printf 'ELSE_OK\\n' > %s ; printf 'ELSE_SIDE\\n' > %s", OUT, SIDE);
        const char *argv[] = {"sh", "-c", buf};
        ifcmd.cmds[2] = mk_simple_argv(3, argv);
    }
#else
# error "CASE doit être 1, 2 ou 3"
#endif

    int ret = run_command_if_complexe(&ifcmd, OUT, ERR);
    printf("ret=%d\n", ret);

#if CASE == 1
    // Attendus :
    // - OUT contient THEN_OK
    // - OUT ne contient pas THEN_SHOULD_NOT / ELSE_OK (normalement pas écrit)
    // - ret == 0 (then -> sh -c ... retourne 0 si ok)
    if (!file_contains(OUT, "THEN_OK")) {
        fprintf(stderr, "[FAIL] OUT ne contient pas THEN_OK\n");
        return 2;
    }
    if (file_contains(OUT, "THEN_SHOULD_NOT") || file_contains(OUT, "ELSE_OK")) {
        fprintf(stderr, "[FAIL] OUT contient une valeur interdite\n");
        return 3;
    }
    if (ret != 0) {
        fprintf(stderr, "[FAIL] ret attendu 0, obtenu %d\n", ret);
        return 4;
    }

#elif CASE == 2
    // Attendus :
    // - OUT contient ELSE_OK
    // - OUT ne contient pas THEN_SHOULD_NOT
    // - ret == 0 (else -> sh -c printf... retourne 0)
    if (!file_contains(OUT, "ELSE_OK")) {
        fprintf(stderr, "[FAIL] OUT ne contient pas ELSE_OK\n");
        return 2;
    }
    if (!file_contains(SIDE, "ELSE_SIDE")) {
        fprintf(stderr, "[FAIL] SIDE ne contient pas ELSE_SIDE\n");
        return 5;
    }
    if (file_contains(OUT, "THEN_SHOULD_NOT")) {
        fprintf(stderr, "[FAIL] THEN a été exécuté alors qu'il ne devait pas\n");
        return 3;
    }
    if (ret != 0) {
        fprintf(stderr, "[FAIL] ret attendu 0, obtenu %d\n", ret);
        return 4;
    }
#elif CASE == 3
    // Attendus :
    // - OUT contient THEN_OK
    // - SIDE contient THEN_SIDE
    // - OUT/SIDE ne contiennent pas ELSE_*
    // - ret == 0
    if (!file_contains(OUT, "THEN_OK")) {
        fprintf(stderr, "[FAIL] OUT ne contient pas THEN_OK\n");
        return 2;
    }
    if (!file_contains(SIDE, "THEN_SIDE")) {
        fprintf(stderr, "[FAIL] SIDE ne contient pas THEN_SIDE\n");
        return 3;
    }
    if (file_contains(OUT, "ELSE_OK") || file_contains(SIDE, "ELSE_SIDE")) {
        fprintf(stderr, "[FAIL] ELSE a été exécuté alors qu'il ne devait pas\n");
        return 4;
    }
    if (ret != 0) {
        fprintf(stderr, "[FAIL] ret attendu 0, obtenu %d\n", ret);
        return 5;
    }
#endif

    free_command_local(&ifcmd);
    return 0;
}