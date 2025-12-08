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

#include "integers.h"   // en haut du fichier si pas déjà fait
#include "Task.h"
#include "Erraid.h"
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <ctype.h>
#include <sys/stat.h>
#include "Command.h"
#include "Timing.h"
#include "Exec_command.h"
#include <fcntl.h>
#include <unistd.h>
#include <linux/limits.h>
#include <string.h>
#include <time.h>
#include <unistd.h>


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
task *load_single_task(const char *task_dir, uint32_t id) {
    task *t = calloc(1, sizeof(task));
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

        task *t = load_single_task(fullpath, id);
        if (!t) {
            fprintf(stderr, "erraid_load_tasks: impossible de charger la tâche %s\n",
                    ent->d_name);
            return -1;
        }

        /* agrandir le tableau de tâches */
        task **new_tab = realloc(e->tasks, (e->count + 1) * sizeof(task *));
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
int timing_matches_now(const timing *t, const struct tm *now) {
    if (!t || !now) return 0;

    int minute = now->tm_min;   // 0..59
    int hour   = now->tm_hour;  // 0..23
    int wday   = now->tm_wday;  // 0 = dimanche

    if (!(t->minutes    & (1ULL << minute))) return 0;
    if (!(t->hours      & (1U   << hour)))   return 0;
    if (!(t->daysOfWeek & (1U   << wday)))   return 0;

    return 1;
}



/**
 * Ajoute un enregistrement dans tasks/<id>/times-exitcodes :
 *   TIME <uint64> (secondes depuis l'époque)
 *   EXITCODE <uint32>
 *
 * Format binaire, big-endian, en utilisant integers.c.
 * Retourne 0 si OK, -1 en cas d'erreur.
 */
static int append_time_exitcode(const char *tasks_root,
                                const task *t,
                                time_t when,
                                int exitcode)
{
    if (!tasks_root || !t) return -1;

    char path[PATH_MAX];
    snprintf(path, sizeof(path), "%s/%u/times-exitcodes", tasks_root, t->id);

    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0) {
        perror("append_time_exitcode: open");
        return -1;
    }

    uint64_t ts   = (uint64_t)when;
    uint16_t code;
    if (exitcode >= 0 && exitcode <= 0xFFFF) {
        code = (uint16_t) exitcode;
    } else {
        code = 0xFFFF;
    }

    // On s’aligne sur ton style dans Timing.c : on utilise write_uintXX
    // et on ne sur-vérifie pas leur retour.
    write_uint64(fd, ts);
    write_uint16(fd, code);

    if (close(fd) < 0) {
        perror("append_time_exitcode: close");
        return -1;
    }

    return 0;
}

int erraid_run(erraid *e, const char *tasks_root) {
    if (!e || !tasks_root) return -1;
    if (erraid_load_tasks(e, tasks_root) != 0) {
        fprintf(stderr, "erraid_run: impossible de charger les tâches\n");
        return -1;
    }

    while (1) {
        time_t now_t = time(NULL);
        if (now_t == (time_t)-1) {
            perror("erraid_run: time");
            sleep(60);
            continue;
        }

        struct tm now;
        if (!localtime_r(&now_t, &now)) {
            perror("erraid_run: localtime_r");
            sleep(60);
            continue;
        }

        if (now.tm_sec != 0) {
            sleep(60 - now.tm_sec);
            now_t = time(NULL);
            localtime_r(&now_t, &now);
        }

        for (size_t i = 0; i < e->count; i++) {
            task *t = e->tasks[i];
            if (!t || !t->timing || !t->cmd)
                continue;  // tâche incomplète

            if (!timing_matches_now(t->timing, &now))
                continue;  // pas pour cette minute

            char stdout_path[PATH_MAX];
            char stderr_path[PATH_MAX];

            snprintf(stdout_path, sizeof(stdout_path),
                     "%s/%u/stdout", tasks_root, t->id);
            snprintf(stderr_path, sizeof(stderr_path),
                     "%s/%u/stderr", tasks_root, t->id);

            int ret = 0;
            int pidq = fork() ; 
            if (pidq == 0) {
                if (t->cmd->type == TYPE_SIMPLE) {
                    ret = run_command_if_simple(t->cmd,
                                                stdout_path,
                                                stderr_path);
                } else {
                    ret = run_command_if_complexe(t->cmd,
                                                stdout_path,
                                                stderr_path);
                }

                /* Mise à jour du fichier times-exitcodes (format binaire) */
                if (append_time_exitcode(tasks_root, t, now_t, ret) != 0) {
                    fprintf(stderr,
                            "erraid_run: échec d'écriture dans times-exitcodes pour la tâche %u\n",
                            t->id);
                }
                exit(0);
            }
        (void)ret; // pour l’instant on évite un warning

            
        }
        now_t = time(NULL);
        localtime_r(&now_t, &now);
        int to_sleep = 60 - now.tm_sec;
        if (to_sleep <= 0) to_sleep = 1;
        sleep(to_sleep);
    }

    return 0;
}



