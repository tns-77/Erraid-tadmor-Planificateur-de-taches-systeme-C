#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <stdint.h>
#include "linux/limits.h"
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include "Protocole.h"  // OPCODE_*, ANSTYPE_*, ERRCODE_*, reply
// + tes includes de désérialisation si besoin plus tard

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



static void print_error_reply(const reply *rep)
{
    switch (rep->err_data.errcode) {
        case ERRCODE_NF:
            printf("ERREUR (NF) : identifiant de tâche non trouvé.\n");
            break;
        case ERRCODE_NR:
            printf("ERREUR (NR) : la tâche n'a pas encore été exécutée.\n");
            break;
        default:
            printf("ERREUR : code inconnu 0x%04X.\n", rep->err_data.errcode);
            break;
    }
}

static void print_output_string(const String *s)
{
    if (!s || s->length == 0 || s->data == NULL) {
        putchar('\n');
        return;
    }

    fwrite(s->data, 1, s->length, stdout);

    /* Optionnel : garantir une fin de ligne */
    if (s->data[s->length - 1] != '\n')
        putchar('\n');
}

static void print_times_exitcodes(const reply *rep)
{
    printf("%u run(s)\n", rep->ok_data.nb_runs);

    for (uint32_t i = 0; i < rep->ok_data.nb_runs; i++) {
        const task_run_wrapper *r = &rep->ok_data.runs[i];

        if (r->exitcode == 0xFFFF) {
            printf("- time=%lld exitcode=NA\n", (long long)r->time);
        } else {
            printf("- time=%lld exitcode=%u\n", (long long)r->time, r->exitcode);
        }
    }
}

static void print_list(const reply *rep)
{
    printf("%u tâche(s)\n", rep->ok_data.nb_tasks);

    /* Ici tu peux afficher chaque tâche proprement, mais il me faut
       la définition exacte de `task` + tes fonctions d’affichage.
       À défaut, tu laisses juste le nombre (ça compile). */

    // for (uint32_t i = 0; i < rep->ok_data.nb_tasks; i++) {
    //     const task *t = &rep->ok_data.tasks[i];
    //     ... print t ...
    // }
}

static void print_reply(uint16_t opcode, const reply *rep)
{
    if (!rep) return;

    if (rep->anstype == ANSTYPE_ER) {
        print_error_reply(rep);
        return;
    }

    /* rep->anstype == OK */
    switch (opcode) {
        case OPCODE_LIST:
            print_list(rep);
            break;

        case OPCODE_TIMES:
            print_times_exitcodes(rep);
            break;

        case OPCODE_STDOUT:
            print_output_string(&rep->ok_data.output);
            break;

        case OPCODE_STDERR:
            print_output_string(&rep->ok_data.output);
            break;

        case OPCODE_REMOVE:
        case OPCODE_TERMINATE:
            printf("OK\n");
            break;

        case OPCODE_CREATE:
        case OPCODE_COMBINE:
            /* Attention : ton reply.ok_data n'a pas de champ TASKID.
               Si tu veux afficher l'id créé, il faut ajouter uint64_t taskid
               dans ok_data (ou gérer à part). */
            printf("OK\n");
            break;

        default:
            printf("OK (opcode=0x%04X)\n", opcode);
            break;
    }
}

/* ---------- MAIN ---------- */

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

    /* Choix de l'opcode selon le mode */
    uint16_t opcode = 0;
    switch (mode) {
        case 1: opcode = OPCODE_LIST;   break;
        case 2: opcode = OPCODE_TIMES;  break;
        case 3: opcode = OPCODE_STDOUT; break;
        case 4: opcode = OPCODE_STDERR; break;
        default: usage(argv[0]);
    }

    /* ------------------------------------------------------------
       ICI : tu fais la partie communication (ou tu appelles une fonction)
         1) ouvrir les pipes dans pipes_dir
         2) envoyer la requête (opcode + éventuellement taskid)
         3) lire la réponse et remplir une struct reply rep
       ------------------------------------------------------------ */

    reply rep;
    memset(&rep, 0, sizeof(rep));

    /* Exemple : supposons que rep est maintenant rempli correctement.
       (Tu remplaceras ceci par ton vrai code de lecture pipe) */

    // rep.anstype = ANSTYPE_OK;
    // ... remplir rep.ok_data selon opcode ...

    /* Affichage terminal basé sur la structure reply */
    print_reply(opcode, &rep);

    /* Libération (si tu as alloué des champs dans rep) */
    // free_reply(&rep);  // Attention : ta free_reply actuelle free(rep) -> si rep est sur pile, ça crash.
    // => soit rep est alloué via malloc, soit tu fais une fonction free_reply_content().

    (void)pipes_dir;
    (void)taskid;

    return 0;
}
