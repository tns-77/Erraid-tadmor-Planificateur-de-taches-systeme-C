#ifndef ERRAID_H
#define ERRAID_H
#include <stddef.h>
#include "Task.h"

typedef struct {
    task **tasks;       // tableau de pointeurs vers Task
    size_t count;       // nombre de tâches
} erraid;

// Crée une instance vide du démon
erraid *erraid_create();

// Libère tout
void erraid_free(erraid *e);
task *load_single_task(const char *task_dir, uint64_t id);

// Charge les tâches depuis l'arborescence tasks/
int erraid_load_tasks(erraid *e, const char *tasks_root);

// Boucle principale : vérifie les timings et exécute si nécessaire
int erraid_run(erraid *e, const char *tasks_root,const char *pipedir,int foreground );

#endif
