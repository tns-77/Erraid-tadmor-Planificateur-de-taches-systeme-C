#ifndef ERRAID_H
#define ERRAID_H

#include "Task.h"
#include <cstddef>

typedef struct {
    Task **tasks;       // tableau de pointeurs vers Task
    size_t count;       // nombre de tâches
} ErraID;

// Crée une instance vide du démon
ErraID *erraid_create();

// Libère tout
void erraid_free(ErraID *e);

// Charge les tâches depuis l'arborescence tasks/
void erraid_load_tasks(ErraID *e, const char *tasks_root);

// Boucle principale : vérifie les timings et exécute si nécessaire
void erraid_run(ErraID *e);

#endif
