#ifndef TASK_H
#define TASK_H

#include <stdint.h>
#include "../Serialisation/Command.h"
#include "../Serialisation/Timing.h"

typedef struct Task {
    uint32_t id;        // identifiant unique = nom du dossier
    command *cmd;       // la commande associée (simple ou complexe)
    timing *timing;     // les dates/horaires d’exécution
} task;


task *make_task(uint32_t id, command *cmd, timing *timing);

void free_task(task *t);


#endif