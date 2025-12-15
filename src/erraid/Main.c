#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <linux/limits.h>
#include "Erraid.h"

int main(int argc, char *argv[]) {

    /*if (argc < 2) {
        fprintf(stderr,
            "Usage: %s <repertoire tasks/>  OU  %s -r <racine>\n", argv[0], argv[0]);
        return EXIT_FAILURE;

    }
       const char *tasks_root = NULL;*/
 

    const char *tasks_root = "tasks";
    char tasks_path[PATH_MAX];
    if (argc == 2) {
        tasks_root = argv[1];
    } else if (argc >= 3 && strcmp(argv[1], "-r") == 0) {
        snprintf(tasks_path, sizeof(tasks_path), "%s/tasks", argv[2]);
        tasks_root = tasks_path;
    }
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