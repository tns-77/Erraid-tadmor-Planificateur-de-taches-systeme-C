#include <stdlib.h>
#include <stdio.h>
#include "Task.h"
#include <unistd.h>
#include <stdio.h>

/**
 * Crée une nouvelle Task.
 *
 * @param id      : identifiant unique de la tâche
 * @param cmd     : pointeur vers la commande associée (déjà allouée)
 * @param timing  : pointeur vers la structure timing associée (déjà allouée)
 *
 * @return pointeur vers la Task nouvellement créée
 */
task *make_task(uint64_t id, command *cmd, timing *timing) {
    task *t = malloc(sizeof(task));
    if (!t) return NULL;

    t->id = id;
    t->cmd = cmd;
    t->timing = timing;

    return t;
}

/**
 * Libère l'espace associé à une Task.
 *
 * Cette fonction libère :
 *   - la commande cmd via free_command()
 *   - le timing via free_timing()
 *   - puis la structure Task elle-même
 */
void free_task(task *t) {
    if (!t) return;
    if (t->cmd) {
        command_free(t->cmd);
    }
    if (t->timing) {
        free(t->timing);
    }
    free(t);
}

/**
 * serialize_task - Sérialise une tâche vers un descripteur de fichier
 *
 * @param fd   : descripteur de fichier ouvert en écriture
 * @param t    : pointeur vers la task à sérialiser
 *
 * Cette fonction écrit les champs de la structure task dans l'ordre :
 *   1. id       (uint64_t)
 *   2. cmd      (via serialize_command)
 *   3. timing   (via write_timing)
 *
 * Retour :
 *   0  : succès
 *  -1  : erreur (malloc ou écriture)
 */
int serialize_task(int fd, const task *t) {
    if (!t) return -1;

    // 1. Écrire l'identifiant
    write_uint64(fd, t->id);

    // 2. Sérialiser la commande associée
    if (t->cmd) {
        if (serialize_command(fd, t->cmd) < 0) {
            fprintf(stderr, "Erreur : impossible de sérialiser la commande\n");
            return -1;
        }
    } else {
        fprintf(stderr, "Erreur : task sans commande\n");
        return -1;
    }

    // 3. Sérialiser le timing
    if (t->timing) {
        if (write_timing(fd, t->timing) < 0) {
            fprintf(stderr, "Erreur : impossible de sérialiser le timing\n");
            return -1;
        }
    } else {
        fprintf(stderr, "Erreur : task sans timing\n");
        return -1;
    }

    return 0;
}
