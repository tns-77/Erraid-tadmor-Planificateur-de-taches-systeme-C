/**
 * erraid.c
 *
 * Implémentation du démon ErraID : chargement, stockage et gestion
 * des tâches à exécuter. Ce module parcourt l’arborescence "tasks/"
 * définie dans le sujet, désérialise chaque tâche (commande + timing),
 * et les instancie sous forme de structures Task.
 *
 * Fonctionnalités principales :
 *   - erraid_create() : initialise une instance vide du démon
 *   - erraid_free()   : libère toutes les tâches et la mémoire associée
 *   - erraid_load_tasks() : lit l’arborescence "tasks/" et charge
 *         récursivement les commandes et timings de chaque tâche
 *  
 *
 * Ce fichier s’appuie sur :
 *   - la désérialisation des commandes (command_load_from_directory)
 *   - la lecture des timings (read_timing)
 *   - la structure Task définie dans Task.h
 *
 * Auteur : BOUNZOU Kenz
 */


#include "Task.h"
#include "Erraid.h"
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <ctype.h>
#include <sys/stat.h>
#include "Command.h"
#include "Timing.h"
#include <fcntl.h>
#include <unistd.h>
#include <linux/limits.h>
#include <string.h>


erraid *erraid_create() {
    erraid *e = calloc(1, sizeof(erraid));
    if (!e) {
        fprintf(stderr, "Erreur: impossible d’allouer Erraid\n");
        exit(EXIT_FAILURE);
    }

    e->tasks = NULL;
    e->count = 0;
    return e;
}

void erraid_free(erraid *e) {
    if (!e) return;

    for (size_t i = 0; i < e->count; i++) {
        free_task(e->tasks[i]);
    }

    free(e->tasks);
    free(e);
}




/**
 * Charge UNE tâche à partir d’un répertoire tasks/<id>.
 * - task_dir : chemin vers le dossier (ex: "tasks/412")
 * - id       : identifiant numérique (412)
 */
Task *load_single_task(const char *task_dir, uint32_t id) {
    Task *t = calloc(1, sizeof(Task));
    if (!t) return NULL;

    t->id = id;

    char path[PATH_MAX];

    // déserialialisation de la commande
    snprintf(path, sizeof(path), "%s/cmd", task_dir);
    t->cmd = command_load_from_directory(path);
    if (!t->cmd) {
        // commande illisible, abnadon 
        free(t);
        return NULL;
    }
    // déserialisation du timing
    snprintf(path, sizeof(path), "%s/timing", task_dir);
    int fd = open(path, O_RDONLY);
    if (fd >= 0) {
        t->timing = malloc(sizeof(timing));
        if (!t->timing) {
            command_free(t->cmd);
            free(t);
            close(fd);
            return NULL;
        }

        if (read_timing(fd, t->timing) != 0) {
            // timing corrompu → on oublie le timing
            free(t->timing);
            t->timing = NULL;
        }
        close(fd);
    } else {
        t->timing = NULL;
    }

    return t;
}


int erraid_load_tasks(erraid *e, const char *tasks_root) {
    if (!e || !tasks_root) return -1;

    DIR *d = opendir(tasks_root);
    if (!d) {
        perror("erraid_load_tasks: opendir, probleme lors de l'ouverture du répertoire");
        return -1;
    }

    struct dirent *ent;

    while ((ent = readdir(d)) != NULL) {

        /* ignorer . et .. */
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, ".."))
            continue;

        //on  regarde que les noms de dossier qui commencent par un chiffre 
        if (!isdigit((unsigned char)ent->d_name[0]))
            continue;

        char fullpath[PATH_MAX];
        snprintf(fullpath, sizeof(fullpath), "%s/%s", tasks_root, ent->d_name);

        struct stat st;
        if (stat(fullpath, &st) != 0 || !S_ISDIR(st.st_mode)) {
            continue; 
        }

        /* convertir le nom du dossier en id numérique */
        uint32_t id = (uint32_t)strtoul(ent->d_name, NULL, 10);

        Task *t = load_single_task(fullpath, id);
        if (!t) {
            fprintf(stderr, "erraid_load_tasks: impossible de charger la tâche %s\n",
                    ent->d_name);
            return -1;
        }

        /* agrandir le tableau de tâches */
        Task **new_tab = realloc(e->tasks, (e->count + 1) * sizeof(Task *));
        if (!new_tab) {
            fprintf(stderr, "erraid_load_tasks: realloc échoué\n");
            free_task(t);
            closedir(d);
            return -1;
        }
        e->tasks = new_tab;
        e->tasks[e->count] = t;
        e->count += 1;
        printf("-> OK (%zu tâches chargées)\n", e->count);
    }

    closedir(d);
    return 0;
}



