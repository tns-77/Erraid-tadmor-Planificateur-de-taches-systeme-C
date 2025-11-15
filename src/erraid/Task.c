#include <stdlib.h>
#include "Task.h"

/**
 * Crée une nouvelle Task.
 *
 * @param id      : identifiant unique de la tâche
 * @param cmd     : pointeur vers la commande associée (déjà allouée)
 * @param timing  : pointeur vers la structure timing associée (déjà allouée)
 *
 * @return pointeur vers la Task nouvellement créée
 */
Task *make_task(uint32_t id, command *cmd, timing *timing) {
    Task *t = malloc(sizeof(Task));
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
void free_task(Task *t) {
    if (!t) return;
    if (t->cmd) {
        free_command(t->cmd);
    }
    if (t->timing) {
        free_timing(t->timing);
    }
    free(t);
}
