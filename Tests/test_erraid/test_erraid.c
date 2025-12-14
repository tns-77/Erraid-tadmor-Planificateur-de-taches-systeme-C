#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include <linux/limits.h>
#include "Erraid.h"
#include "Task.h"

/**
 * Test basique de erraid_create :
 *  - le pointeur retourné ne doit pas être NULL
 *  - e->tasks doit être NULL
 *  - e->count doit être 0
 */
static void test_erraid_create(void) {
    printf("[TEST] erraid_create...\n");

    erraid *e = erraid_create();
    assert(e != NULL);
    assert(e->tasks == NULL);
    assert(e->count == 0);

    erraid_free(e);

    printf("  -> OK\n");
}


static void test_load_single_task(const char *tasks_root, const char *id_str) {
    printf("[TEST] load_single_task pour id=%s...\n", id_str);

    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", tasks_root, id_str);

    uint64_t id = (uint64_t)strtoul(id_str, NULL, 10);

    task *t = load_single_task(path, id);
    assert(t != NULL);
    assert(t->id == id);
    assert(t->cmd != NULL);   // une commande doit exister

    // le timing peut être NULL si tâche abstraite, donc on ne force pas
    printf("  -> Task chargée : id=%u, cmd=%p\n",
           t->id, (void*)t->cmd);
    if (t->timing) {
        print_timing_human(t->timing);
    } else {
        printf("  (pas de timing pour cette tâche)\n");
    }
    print_command_tree(t->cmd);

    free_task(t);

    printf("  -> OK\n");
}

/**
 * Test de erraid_load_tasks :
 *  - charge les tâches depuis un répertoire tasks_root
 *  - vérifie que le chargement réussit
 *  - vérifie qu'au moins une tâche a été chargée
 *
 * Remarque : 
 *   On passe le chemin vers le dossier 'tasks' en argument du programme.
 *   Exemple d'utilisation :
 *     ./test_erraid /chemin/vers/exemple/tasks
 */
static void test_erraid_load_tasks(const char *tasks_root) {
    printf("[TEST] erraid_load_tasks sur '%s'...\n", tasks_root);

    erraid *e = erraid_create();
    int res = erraid_load_tasks(e, tasks_root);

    assert(res == 0);          // la fonction doit réussir
    assert(e->count > 0);      // il doit y avoir au moins une tâche

    // Vérifications simples sur les tâches chargées
    for (size_t i = 0; i < e->count; i++) {
        task *t = e->tasks[i];
        assert(t != NULL);
        assert(t->cmd != NULL);         // une commande doit être présente

        // le timing peut être NULL pour une tâche abstraite, donc on ne teste pas sa présence
        printf("  -> Task id=%u, cmd=%p\n",t->id, (void *)t->cmd);
        if (t->timing) {
            print_timing_human(t->timing);
        } else {
            printf("  (pas de timing pour cette tâche)\n");
        }
        print_command_tree(t->cmd);

    }
        printf("  -> OK (%zu tâches chargées)\n", e->count);

    erraid_free(e);

}

/**
 * main de test :
 *  - argv[1] doit contenir le chemin du répertoire tasks/
 */
int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr,
            "Usage: %s <chemin_vers_repertoire_tasks> <id_tache>\n"
            "Exemple: %s Tests/arbo1/tasks 412\n",
            argv[0], argv[0]);
        return EXIT_FAILURE;
    }

    const char *tasks_root = argv[1];
    const char *id_str = argv[2];

    test_erraid_create();
    test_load_single_task(tasks_root, id_str);
    test_erraid_load_tasks(tasks_root);

    printf("\nTous les tests erraid sont PASSÉS ✅\n");
    return EXIT_SUCCESS;
}

