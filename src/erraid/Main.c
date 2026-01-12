#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <linux/limits.h>
#include <unistd.h>
#include <pwd.h>
#include <signal.h>

#include "Erraid.h"
#include <bits/getopt_core.h>

/**
 * Récupère le nom d'utilisateur courant.
 * Retourne "unknown" si le nom ne peut pas être déterminé. 
 */
static const char *get_username(void) {
    const char *u = getenv("USER");
    if (u && u[0] != '\0') return u;

    struct passwd *pw = getpwuid(getuid());
    if (pw && pw->pw_name && pw->pw_name[0] != '\0') return pw->pw_name;

    return "unknown";
}
/**
 * Affiche l’aide à l’utilisation à l'utilisateur.
 *
 * prog : nom du programme   
 */
static void usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s [-F] [-R RUN_DIR] [-P PIPES_DIR]\n"
            "  -F            : exécution en avant-plan (sans démonisation)\n"
            "  -R RUN_DIR     : répertoire de stockage (défaut /tmp/$USER/erraid)\n"
            "  -P PIPES_DIR   : répertoire des tubes (défaut RUN_DIR/pipes)\n",
            prog);
}

 



/**
 * Fonction principale du démon Erraid.
 *
 * Initialise Erraid, charge les tâches depuis le répertoire spécifié,
 * puis entre dans la boucle principale pour gérer les requêtes.
 *
 * argc : nombre d’arguments
 * argv : tableau des arguments
 *
 * Retourne 0 en cas de succès, une valeur non nulle en cas d’erreur.
 */
int main(int argc, char *argv[]) {
    int foreground = 0;
    const char *run_dir_opt = NULL;
    const char *pipes_dir_opt = NULL;

    int c;
    while ((c = getopt(argc, argv, "FR:P:")) != -1) {
        switch (c) {
            case 'F':
                foreground = 1;
                break;
            case 'R':
                run_dir_opt = optarg;
                break;
            case 'P':
                pipes_dir_opt = optarg;
                break;
            default:
                usage(argv[0]);
                return EXIT_FAILURE;
        }
    }

    if (optind != argc) {
        usage(argv[0]);
        return EXIT_FAILURE;
    }

    char run_dir[PATH_MAX];
    if (run_dir_opt) {
        if (strlen(run_dir_opt) >= sizeof(run_dir)) {
            fprintf(stderr, "RUN_DIR trop long\n");
            return EXIT_FAILURE;
        }
        strncpy(run_dir, run_dir_opt, sizeof(run_dir));
        run_dir[sizeof(run_dir) - 1] = '\0';
    } else {
        snprintf(run_dir, sizeof(run_dir), "/tmp/%s/erraid", get_username());
    }

    char tasks_root[PATH_MAX];
    snprintf(tasks_root, sizeof(tasks_root), "%s/tasks", run_dir);

    char pipes_dir[PATH_MAX];
    if (pipes_dir_opt) {
        if (strlen(pipes_dir_opt) >= sizeof(pipes_dir)) {
            fprintf(stderr, "PIPES_DIR trop long\n");
            return EXIT_FAILURE;
        }
        strncpy(pipes_dir, pipes_dir_opt, sizeof(pipes_dir));
        pipes_dir[sizeof(pipes_dir) - 1] = '\0';
    } else {
        snprintf(pipes_dir, sizeof(pipes_dir), "%s/pipes", run_dir);
    }

    printf("== Erraid ==\n");
    printf("RUN_DIR   : %s\n", run_dir);
    printf("TASKS_DIR : %s\n", tasks_root);
    printf("PIPES_DIR : %s\n", pipes_dir);

    erraid *e = erraid_create();
    if (e == NULL) {
        fprintf(stderr, "Erreur : impossible de créer Erraid\n");
        return EXIT_FAILURE;
    }

    // À faire juste après : mettre à jour la signature dans Erraid.h/.c
    int ret = erraid_run(e, tasks_root, pipes_dir, foreground);

    erraid_free(e);
    return (ret == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
