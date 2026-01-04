#ifndef TASK_H
#define TASK_H

#include <stdint.h>
#include "../Serialisation/Command.h"
#include "../Serialisation/Timing.h"

typedef struct Task {
    uint64_t id;        // identifiant unique = nom du dossier
    command *cmd;       // la commande associée (simple ou complexe)
    timing *timing;     // les dates/horaires d’exécution
} task;

/**
 * Crée une nouvelle Task.
 *
 * @param id      : identifiant unique de la tâche
 * @param cmd     : pointeur vers la commande associée (déjà allouée)
 * @param timing  : pointeur vers la structure timing associée (déjà allouée)
 *
 * @return pointeur vers la Task nouvellement créée
 */
task *make_task(uint64_t id, command *cmd, timing *timing);


/**
 * Libère l'espace associé à une Task.
 *
 * Cette fonction libère :
 *   - la commande cmd via free_command()
 *   - le timing via free_timing()
 *   - puis la structure Task elle-même
 */
void free_task(task *t);


#endif