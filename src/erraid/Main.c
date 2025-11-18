#include <stdio.h>
#include <stdlib.h>
#include "Erraid.h"

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr,
            "Usage: %s <arborescence des taches>\n", argv[0]);
        return EXIT_FAILURE;
    }
    const char *tasks_root = argv[1];
    printf("== Erraid ==\n");
    printf("Chargement des tâches depuis : %s\n", tasks_root);
    erraid *e = erraid_create();
    if(e == NULL) {
        fprintf(stderr, "Erreur : impossible de créer Erraid\n");
        return EXIT_FAILURE;
    }
    int ret = erraid_run(e, tasks_root);
    erraid_free(e);
    return (ret == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}