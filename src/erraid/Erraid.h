#ifndef ERRAID_H
#define ERRAID_H

#include "Task.h"

typedef struct {
    Task **tasks;       // tableau de pointeurs vers Task
    size_t count;       // nombre de tâches
} erraid;

// Crée une instance vide du démon
erraid *erraid_create();

// Libère tout
void erraid_free(erraid *e);

// Charge les tâches depuis l'arborescence tasks/
void erraid_load_tasks(erraid *e, const char *tasks_root);

// Boucle principale : vérifie les timings et exécute si nécessaire
void erraid_run(erraid *e);

#endif
