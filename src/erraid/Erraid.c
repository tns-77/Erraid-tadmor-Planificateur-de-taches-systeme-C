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
 * Auteur : BOUNZOU Kenz -TALBI Anis
 */

#include "integers.h"   // en haut du fichier si pas déjà fait
#include "Task.h"
#include "Erraid.h"
#include "Protocole.h"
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
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <linux/limits.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <errno.h>
#include <sys/select.h>  // pour select(), fd_set, FD_ZERO, FD_SET
#include <sys/time.h>    
#include <signal.h>
#include <sys/wait.h>

static int handle_request(int req_fd, const char*rep, erraid *e,const char* task_root);
static int rm_rf(const char *path);
static void remove_task_from_memory(erraid *e, uint64_t taskid);
static int mkdir_p(const char *path, mode_t mode);
static uint64_t next_max_taskid_on_disk(const char *tasks_root);
static uint64_t next_taskid_in_memory(const erraid *e);
static int create_task_simple_on_disk(const char *tasks_root, uint64_t id,const timing *ti,const arguments *args);
static int daemonize(void);
static int create_task_sequence_on_disk(const char *tasks_root,
                                        uint64_t new_id,
                                        const timing *ti,
                                        const uint64_t *ids,
                                        uint32_t n);
static int copy_file_fd(const char *src, const char *dst);
static task *find_task_by_id(const erraid *e, uint64_t id);

static int create_task_pipeline_on_disk(const char *tasks_root, uint64_t new_id,const timing *ti,const uint64_t *ids,uint32_t n);
static int create_task_if_on_disk(const char *tasks_root,
                                  uint64_t new_id,
                                  const timing *ti,
                                  const uint64_t *ids,
                                  uint32_t n);
static int copy_dir_contents(const char *src_dir, const char *dst_dir);

static uint64_t g_next_taskid = 1;
/**
 * Crée une instance vide du démon Erraid.
 * Retourne un pointeur vers l’instance allouée, ou NULL en cas d’erreur.
 */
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
/**
 * Libère toute la mémoire associée à une instance Erraid.
 */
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
task *load_single_task(const char *task_dir, uint64_t id) {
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
            /* timing corrompu -> on force timing abstrait */
            memset(t->timing, 0, sizeof(timing));
        }
        close(fd);
    } else {
        t->timing = NULL;
    }

    return t;
}

/**
 * Charge toutes les tâches depuis l’arborescence tasks/
 * située dans tasks_root.
 *
 * Remplit le tableau e->tasks et met à jour e->count.
 *
 * Retourne 0 si OK, -1 en cas d’erreur.
 */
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
        uint64_t id = (uint64_t)strtoul(ent->d_name, NULL, 10);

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
/**
 * Vérifie si le timing t correspond au temps actuel now.
 *
 * Retourne 1 si le timing correspond, 0 sinon.
 */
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
    snprintf(path, sizeof(path), "%s/%lu/times-exitcodes", tasks_root, t->id);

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
/**
 * Lance le démon Erraid.
 *
 * - e          : instance Erraid initialisée
 * - tasks_root : chemin vers le dossier "tasks/"
 * - pipes_dir  : chemin vers le dossier des pipes nommés
 * - foreground : si non nul, ne pas se détacher (mode premier plan)
 *
 * Retourne 0 en cas de succès, une valeur non nulle en cas d’erreur.
 */
int erraid_run(erraid *e, const char *tasks_root, const char *pipedir,int foreground) {
    if (!foreground) {
        if (daemonize() < 0) {
            perror("daemonize");
            return -1;
        }
    }
    if (!e || !tasks_root) return -1;
    
    
        /* Crée RUN_DIR/tasks (et les parents) si besoin */
        if (mkdir_p(tasks_root, 0777) < 0) {
            perror("mkdir_p tasks_root");
            return -1;
        }
         const char *pipes_dir = pipedir; // sous-dossier pipes

        /* Crée PIPES_DIR (et les parents) si besoin */
        if (mkdir_p(pipes_dir, 0777) < 0) {
            perror("mkdir_p pipes_dir");
            return -1;
        } 

        if (erraid_load_tasks(e, tasks_root) != 0) {
            fprintf(stderr, "erraid_run: impossible de charger les tâches\n");
            return -1;
        }
        uint64_t max_disk = next_max_taskid_on_disk(tasks_root);
        uint64_t max_mem  = next_taskid_in_memory(e);

        g_next_taskid = (max_disk > max_mem ? max_disk : max_mem) + 1;



    char request_pipe[PATH_MAX];
    char reply_pipe[PATH_MAX];


    snprintf(request_pipe, sizeof(request_pipe), "%s/%s", pipes_dir, "erraid-request-pipe");
    snprintf(reply_pipe, sizeof(reply_pipe), "%s/%s", pipes_dir, "erraid-reply-pipe");

    if (mkfifo(request_pipe, 0666) < 0 && errno != EEXIST) {
        perror("mkfifo request_pipe");
        return -1;
    }

    if (mkfifo(reply_pipe, 0666) < 0 && errno != EEXIST) {
        perror("mkfifo reply_pipe");
        return -1;
    }

    printf("Pipes créés ou déjà existants dans '%s'\n", pipes_dir);

     /* --- Fin création des pipes --- */ 

     /* --- Ouverture des pipes --- */
        int req_fd = open(request_pipe, O_RDWR );
    if (req_fd < 0) { perror("oouverture request_pipe"); exit(1); }


     /* --- Fin ouverture des pipes  ---*/     
    
   time_t next_tick = (time(NULL) / 60 + 1) * 60;



    while (1) {
        time_t now_t = time(NULL);
        
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(req_fd, &rfds);

        struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
        int r = select(req_fd + 1, &rfds, NULL, NULL, &tv);

        if (r < 0) {
            if (errno == EINTR) continue;
            perror("select");
        }

        if (r > 0 && FD_ISSET(req_fd, &rfds)) {
                int stop =handle_request(req_fd, reply_pipe, e,tasks_root);
                if (stop) break;

        }
       
        /* --- Fin gestion des requêtes --- */

         while (waitpid(-1, NULL, WNOHANG) > 0) {} //on empeche les zombies de rester

        now_t = time(NULL);
        if (now_t >= next_tick) {
            struct tm now;
            if (localtime_r(&next_tick, &now) == NULL) {
                perror("localtime_r");
                next_tick += 60;
                continue;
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
                        "%s/%lu/stdout", tasks_root, t->id);
                snprintf(stderr_path, sizeof(stderr_path),
                        "%s/%lu/stderr", tasks_root, t->id);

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
                    if (append_time_exitcode(tasks_root, t, next_tick, ret) != 0) {
                        fprintf(stderr,
                                "erraid_run: échec d'écriture dans times-exitcodes pour la tâche %lu\n",
                                t->id);
                    }
                    _exit(0);
                }
            (void)ret; // pour l’instant on évite un warning
            }
            next_tick += 60;
        }
    }

    close(req_fd);
    return 0;
}

/*
 * Envoie au client le contenu d'un fichier de sortie (stdout ou stderr)
 * de la dernière exécution complète d'une tâche.
 *
 * Format en cas de succès :
 *   ANSTYPE = 'OK'
 *   OUTPUT  = <string> (uint32 length + bytes, sans '\0')
 *
 * En cas d'erreur :
 *   - 'NR' si la tâche n'a jamais été exécutée (fichier absent)
 */
static void send_output_file_or_error(int rep_fd, uint64_t taskid, const char *filename, const char *tasks_root)
{
    char path[PATH_MAX];
    // de la forme task/taskid/(stdout ou stderr)
     snprintf(path, sizeof(path), "%s/%lu/%s",
             tasks_root, (unsigned long)taskid, filename);

    // ouverture du fichier de sortie
    int fd = open(path, O_RDONLY);

    //erreur 
        if (fd < 0) {
            write_uint16(rep_fd, ANSTYPE_ER);
             write_uint16(rep_fd, ERRCODE_NR);
            return;
        }

    // récupération du size du fichier 
    struct stat st;


    if (fstat(fd, &st) < 0) {
        close(fd);
        write_uint16(rep_fd, ANSTYPE_ER);
        write_uint16(rep_fd, 0x4E52); // 'NR'
             close(rep_fd);

        return;
    }

    //Taille envoyée dans le champ <string> 
    uint32_t sze = (uint32_t) st.st_size;
    char *buf = NULL;

    if (sze > 0) {
        // Lecture complète du fichier en mémoire 
        buf = malloc(sze);
        if (!buf) {
            close(fd);
            write_uint16(rep_fd, ANSTYPE_ER);
            write_uint16(rep_fd, 0x4E52); // 'NR'
             close(rep_fd);

            return;
        }

        uint32_t point = 0;

        while (point < sze) {
            ssize_t r = read(fd, buf + point, sze - point);
            if (r <= 0)
                break;
            point += r;
        }
        sze = point; /* Taille réellement lue */
    }

    close(fd);

    /* Réponse OK + OUTPUT<string> */
    write_uint16(rep_fd, ANSTYPE_OK);
    write_uint32(rep_fd, sze);
    if (sze > 0)
        write(rep_fd, buf, sze);

    free(buf);
     close(rep_fd);

}




/*
 * Lit une requête depuis le pipe et agit en conséquence:
 * - D'abbord on décripte le message reçu à travers le pipe en lisant le OPCODE.
 * - Finalement on renvoie la structure dans le pipe en respectant la séralisation dans protocole.md 
 * La structure request/reply ici aide seulement à l'organisation de la réponse
 * req_fd : descripteur du pipe de requête
 * rep_fd : descripteur du pipe de réponse
 */
 
static int handle_request(int req_fd,const char *reply_pipe , erraid *e, const char *tasks_root) {
    uint16_t opcode = read_uint16(req_fd);
    request req;
    req.opcode = opcode;
    req.taskid = 0;
    int rep_fd = open(reply_pipe, O_WRONLY);
    if (rep_fd < 0) {close(rep_fd); perror("open reply"); return 0; }

    if (req.opcode == OPCODE_TIMES ||
    req.opcode == OPCODE_STDOUT ||
    req.opcode == OPCODE_STDERR ||
    req.opcode == OPCODE_REMOVE) {
    req.taskid = read_uint64(req_fd);
}
        switch(req.opcode) {

        case OPCODE_LIST:

            printf("[DEBUG] Requête LIST reçue\n");
            // Réponse OK
            write_uint16(rep_fd, ANSTYPE_OK);
                
            // Nombre de tâches
            write_uint32(rep_fd, e->count);
                
            for (uint64_t i = 0; i < e->count; i++) {
                task *t = e->tasks[i];
            
                // TASKID
                write_uint64(rep_fd, t->id);
            
                // TIMING
                if (write_timing(rep_fd, t->timing) < 0) {
                    fprintf(stderr, "[ERREUR] serialize_timing\n");
                    close(rep_fd); 
                    return 0;
                }
            
                // COMMAND
                if (serialize_command(rep_fd, t->cmd) < 0) {
                    fprintf(stderr, "[ERREUR] serialize_command\n");
                    close(rep_fd); 
                    return 0;
                }
            } 
            break;

        case OPCODE_TIMES:

            printf("[DEBUG] Requête TIMES pour taskid=%lu\n", req.taskid);

            // Chercher la tâche
            task *t = NULL;
            for (size_t i = 0; i < e->count; i++) {
                if (e->tasks[i]->id == req.taskid) {
                    t = e->tasks[i];
                    break;
                }
            }
            if (!t) {
                // ERREUR NF
                write_uint16(rep_fd, ANSTYPE_ER);
                write_uint16(rep_fd, 0x4E46);
                break;
            }
        
            // Ouvrir le fichier times-exitcodes, je suis pas très sûr de code par contre pour l'ouverture 
            char path[PATH_MAX];
            snprintf(path, sizeof(path), "%s/%lu/times-exitcodes",tasks_root, t->id);
            int fd = open(path, O_RDONLY);
                if (fd < 0) {
                    if (errno == ENOENT) {
                        write_uint16(rep_fd, ANSTYPE_OK);
                        write_uint32(rep_fd, 0);
                        break;
                    }
                    perror("open times-exitcodes");
                    write_uint16(rep_fd, ANSTYPE_ER);
                    write_uint16(rep_fd, ERRCODE_NF);
                    break;
                }

        
            // Compter le nombre d'enregistrements
            off_t sz = lseek(fd, 0, SEEK_END);
            if (sz < 0) { 
                close(fd); 
                write_uint16(rep_fd, ANSTYPE_ER);
                 write_uint16(rep_fd, ERRCODE_NF);
                 
                  break; }
            lseek(fd, 0, SEEK_SET);
            uint32_t nbruns = sz / (8+2); // 8+2 = 10 octets par run
            write_uint16(rep_fd, ANSTYPE_OK);
            write_uint32(rep_fd, nbruns);
        
            for (uint32_t i = 0; i < nbruns; i++) {
                uint64_t time = read_uint64(fd);
                uint16_t code = read_uint16(fd);
                write_uint64(rep_fd, time);
                write_uint16(rep_fd, code);
            }
            close(fd);
           
            break;
            
        case OPCODE_STDOUT: {
            printf("[DEBUG] Requête STDOUT pour taskid=%lu\n", req.taskid);

            // vérification de l'existence de la tâche demandée coté client
            task *t = NULL;
            for (size_t i = 0; i < e->count; i++) {
                if (e->tasks[i]->id == req.taskid) {
                    t = e->tasks[i];
                    break;
                }
            }

            // tache inexistante 
            if (!t) {
                write_uint16(rep_fd, ANSTYPE_ER);
                write_uint16(rep_fd, ERRCODE_NF); 
                break;
            }

            // envoie du stdout
            send_output_file_or_error(rep_fd, req.taskid, "stdout",tasks_root);
            break;
        }       

        case OPCODE_STDERR: {
            printf("[DEBUG] Requête STDERR pour taskid=%lu\n", req.taskid);

            // vérification de l'existence de la tâche demandée coté client
            task *t = NULL;
            for (size_t i = 0; i < e->count; i++) {
                if (e->tasks[i]->id == req.taskid) {
                    t = e->tasks[i];
                    break;
                }
            }
            // tache inexistante 
            if (!t) {
                write_uint16(rep_fd, ANSTYPE_ER);
                write_uint16(rep_fd, ERRCODE_NF); // 'NF'
                fprintf(stderr,"[ERREUR] La tâche n'existe pas\n");

                break;
            }
            // Envoi du stderr de la dernière exécution 
            send_output_file_or_error(rep_fd, req.taskid, "stderr",tasks_root);
            break;
        }
        case OPCODE_CREATE: {
            printf("[DEBUG] Requête CREATE reçue\n");

            /* 1) Lire TIMING depuis le pipe */
            timing ti;
            if (read_timing(req_fd, &ti) != 0) {
                fprintf(stderr, "[ERREUR] CREATE: read_timing\n");
                /* Le sujet dit “OK only”, mais si c’est corrompu on renvoie ER */
                write_uint16(rep_fd, ANSTYPE_ER);
                write_uint16(rep_fd, ERRCODE_NF);
                break;
            }

            /* 2) Lire ARGUMENTS depuis le pipe */
            arguments args;
            if (make_arguments_fd(req_fd, &args) != 0) {
                fprintf(stderr, "[ERREUR] CREATE: make_arguments_fd\n");
                write_uint16(rep_fd, ANSTYPE_ER);
                write_uint16(rep_fd, ERRCODE_NF);
                break;
            }

            /* 3) Allouer un nouvel ID (tu as déjà initialisé g_next_taskid au démarrage) */
            uint64_t new_id = g_next_taskid++;

            /* 4) Construire l’arborescence sur disque */
            if (create_task_simple_on_disk(tasks_root, new_id, &ti, &args) != 0) {
                fprintf(stderr, "[ERREUR] CREATE: create_task_simple_on_disk\n");
                arguments_free(&args);
                write_uint16(rep_fd, ANSTYPE_ER);
                write_uint16(rep_fd, ERRCODE_NF);
                break;
            }

            /* args n’est plus nécessaire : on a écrit sur disque */
            arguments_free(&args);

            /* 5) Charger la tâche depuis disque (comme erraid_load_tasks) et l’ajouter en mémoire */
            char fullpath[PATH_MAX];
            snprintf(fullpath, sizeof(fullpath), "%s/%lu", tasks_root, (unsigned long)new_id);

            task *t = load_single_task(fullpath, new_id);
            if (!t) {
                fprintf(stderr, "[ERREUR] CREATE: load_single_task après écriture disque\n");
                /* rollback : on supprime le dossier pour éviter une tâche fantôme */
                rm_rf(fullpath);

                write_uint16(rep_fd, ANSTYPE_ER);
                write_uint16(rep_fd, ERRCODE_NF);
                break;
            }

            task **new_tab = realloc(e->tasks, (e->count + 1) * sizeof(task *));
            if (!new_tab) {
                fprintf(stderr, "[ERREUR] CREATE: realloc\n");
                free_task(t);
                rm_rf(fullpath);
        
                write_uint16(rep_fd, ANSTYPE_ER);
                write_uint16(rep_fd, ERRCODE_NF);
                break;
            }

            e->tasks = new_tab;
            e->tasks[e->count] = t;
            e->count++;

            /* 6) Réponse protocole : OK + TASKID */
            write_uint16(rep_fd, ANSTYPE_OK);
            write_uint64(rep_fd, new_id);
            break;
        }
        case OPCODE_COMBINE: {
            timing ti;
            uint16_t ctype;
            uint32_t n;
            uint64_t *ids = NULL;
            printf("[ERREUR] Requête COMBINE reçue\n");

            /* Lire TIMING */
            if (read_timing(req_fd, &ti) != 0) goto combine_nf;

            /* Lire TYPE et N */
            ctype = read_uint16(req_fd);
            n = read_uint32(req_fd);

            /* Valider suivant type */
            if (ctype == TYPE_SEQUENCE || ctype == TYPE_PIPELINE) {
                if (n == 0) goto combine_nf;
            } else if (ctype == TYPE_IF) {
                if (n != 2 && n != 3) goto combine_nf;
            } else {
                goto combine_nf;
            }

            ids = calloc(n, sizeof(uint64_t));
            if (!ids) goto combine_nf;

            for (uint32_t i = 0; i < n; i++) {
                ids[i] = read_uint64(req_fd);
            }

            /* Vérifier existence des tâches */
            for (uint32_t i = 0; i < n; i++) {
                if (!find_task_by_id(e, ids[i])) goto combine_nf;
            }

            /* Créer nouvelle task */
            uint64_t new_id = g_next_taskid++;

            int ok = -1;
            if (ctype == TYPE_SEQUENCE) {
                ok = create_task_sequence_on_disk(tasks_root, new_id, &ti, ids, n);
            } else if (ctype == TYPE_PIPELINE) {
                ok = create_task_pipeline_on_disk(tasks_root, new_id, &ti, ids, n);
            } else { /* TYPE_IF */
                ok = create_task_if_on_disk(tasks_root, new_id, &ti, ids, n);
            }

            if (ok != 0) {
                char new_dir[PATH_MAX];
                snprintf(new_dir, sizeof(new_dir), "%s/%lu", tasks_root, (unsigned long)new_id);
                rm_rf(new_dir);
                goto combine_nf;
            }

            /* Charger et ajouter en mémoire */
            char new_path[PATH_MAX];
            snprintf(new_path, sizeof(new_path), "%s/%lu", tasks_root, (unsigned long)new_id);

            task *nt = load_single_task(new_path, new_id);
            if (!nt) {
                rm_rf(new_path);
                goto combine_nf;
            }

            task **new_tab = realloc(e->tasks, (e->count + 1) * sizeof(task *));
            if (!new_tab) {
                free_task(nt);
                rm_rf(new_path);
                goto combine_nf;
            }
            e->tasks = new_tab;
            e->tasks[e->count++] = nt;

            /* Consommer anciennes tâches (comme dans l’exemple du sujet) */
            for (uint32_t i = 0; i < n; i++) {
                char old_path[PATH_MAX];
                snprintf(old_path, sizeof(old_path), "%s/%lu", tasks_root, (unsigned long)ids[i]);
                rm_rf(old_path);
                remove_task_from_memory(e, ids[i]);
            }

            free(ids);

            /* Réponse OK + new_id */
            write_uint16(rep_fd, ANSTYPE_OK);
            write_uint64(rep_fd, new_id);
            break;

        combine_nf:
            if (ids) free(ids);
            write_uint16(rep_fd, ANSTYPE_ER);
            write_uint16(rep_fd, ERRCODE_NF);
            fprintf(stderr, "[ERREUR] Requête COMBINE a echoué\n");
    
            break;
        }

        case OPCODE_REMOVE: {
            /* Explication :
               - vérifier que la tâche existe (sinon ER NF)
               - supprimer le dossier tasks_root/<id> (rm_rf)
               - retirer la tâche de e->tasks
            */
            printf("[DEBUG] Requête REMOVE reçue\n");

            task *t = NULL;
            for (size_t i = 0; i < e->count; i++) {
                if (e->tasks[i] && e->tasks[i]->id == req.taskid) {
                    t = e->tasks[i];
                    break;
                }
            }

            if (!t) {
                write_uint16(rep_fd, ANSTYPE_ER);
                write_uint16(rep_fd, ERRCODE_NF); /* 'NF' */
                fprintf(stderr,"[ERREUR] La tâche à REMOVE n'existe pas\n");

                break;
            }

            char dirpath[PATH_MAX];
            snprintf(dirpath, sizeof(dirpath), "%s/%lu",
                     tasks_root, (unsigned long)req.taskid);

            if (rm_rf(dirpath) < 0) {
                perror("rm_rf");
                /* Protocole : seule erreur possible ici = NF (même si c'est une erreur IO en vrai) */
                write_uint16(rep_fd, ANSTYPE_ER);
                write_uint16(rep_fd, ERRCODE_NF);
                break;
            }

            remove_task_from_memory(e, req.taskid);

            write_uint16(rep_fd, ANSTYPE_OK);
            break;
        }
        case OPCODE_TERMINATE:
        printf("TERMINATE\n");
        write_uint16(rep_fd, ANSTYPE_OK);
        close(rep_fd); 
        return 1;
        default:
            fprintf(stderr,"[ERREUR] Requête inconnue: 0x%X\n", req.opcode);
            break;
    }
    close(rep_fd); 
    return 0;

}


/*
 * supprime récursivement un répertoire et son contenu 
*/
static int rm_rf(const char *path)
{
    DIR *d = opendir(path);
    if (!d) {
        /* si le dossier n'existe déjà plus, on considère que c'est OK */
        if (errno == ENOENT) return 0;
        return -1;
    }

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;

        char child[PATH_MAX];
        snprintf(child, sizeof(child), "%s/%s", path, ent->d_name);

        struct stat st;
        if (lstat(child, &st) < 0) {
            closedir(d);
            return -1;
        }

        if (S_ISDIR(st.st_mode)) {
            /* si c'est un dossier, on descend récursivement */
            if (rm_rf(child) < 0) {
                closedir(d);
                return -1;
            }
        } else {
            /* sinon c'est un fichier (ou lien), on unlink */
            if (unlink(child) < 0) {
                closedir(d);
                return -1;
            }
        }
    }

    closedir(d);

    /* maintenant que le dossier est vide, on peut le supprimer */
    if (rmdir(path) < 0)
        return -1;

    return 0;
}


/**
 *  Supprime une tâche de la mémoire (e->tasks) en fonction de son ID */
static void remove_task_from_memory(erraid *e, uint64_t taskid)
{
    if (!e || !e->tasks || e->count == 0) return;

    for (size_t i = 0; i < e->count; i++) {
        if (e->tasks[i] && e->tasks[i]->id == taskid) {
            /* libérer la tâche */
            free_task(e->tasks[i]);

            /* remplacer par la dernière pour éviter de décaler tout le tableau */
            e->tasks[i] = e->tasks[e->count - 1];
            e->tasks[e->count - 1] = NULL;
            e->count--;
            return;
        }
    }
}
/**
 * Renvoie le plus grand ID de tâche présent en mémoire.
 * Retourne 0 si aucune tâche en mémoire.
 */
static uint64_t next_taskid_in_memory(const erraid *e)
{
    uint64_t max_id = 0;
    if (!e || !e->tasks) return 0;

    for (size_t i = 0; i < e->count; i++) {
        if (e->tasks[i] && e->tasks[i]->id > max_id)
            max_id = e->tasks[i]->id;
    }
    return max_id;
}

/**
 * Renvoie le plus grand ID de tâche présent sur le disque (dans tasks_root).
 * Retourne 0 si aucun dossier de tâche.
 */
static uint64_t next_max_taskid_on_disk(const char *tasks_root)
{
    DIR *d = opendir(tasks_root);
    if (!d) {
        if (errno == ENOENT) return 0;  // pas encore de tasks/
        return 0;                       // on reste simple : 0 si erreur
    }

    uint64_t max_id = 0;
    struct dirent *ent;

    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;

            const char *s = ent->d_name;
        uint64_t val = 0;
        int ok = 1;

        for (; *s; s++) {
            if (*s < '0' || *s > '9') { ok = 0; break; }
            val = val * 10 + (uint64_t)(*s - '0');
        }

        if (ok && val > max_id) max_id = val;
    }

    closedir(d);
    return max_id;
}
static int daemonize(void){
    pid_t pid;

    /* 1) premier fork */
    pid = fork();
    if (pid < 0) return -1;
    if (pid > 0) _exit(0);  // le parent sort

    /* 2) nouvelle session, détachement du terminal */
    if (setsid() < 0) return -1;

    /* 3) ignorer SIGHUP + second fork (évite de reprendre un terminal) */
    signal(SIGHUP, SIG_IGN);

    pid = fork();
    if (pid < 0) return -1;
    if (pid > 0) _exit(0);

    /* 4) permissions et répertoire */
    umask(0);
    if (chdir("/") < 0) return -1;

    /* 5) rediriger stdin/stdout/stderr vers /dev/null */
    int fd = open("/dev/null", O_RDWR);
    if (fd < 0) return -1;

    dup2(fd, STDIN_FILENO);
    dup2(fd, STDOUT_FILENO);
    dup2(fd, STDERR_FILENO);

    if (fd > STDERR_FILENO) close(fd);

    return 0;
}


/*
 * Crée sur le disque une tâche simple (TYPE_SIMPLE) avec l'ID donné,
 * le timing et les arguments fournis.
 *
 * Structure des dossiers/fichiers créés :
 * tasks_root/<id>/
 *   timing          (timing sérialisé)
 *   cmd/
 *     type         (uint16 TYPE_SIMPLE)
 *     argv         (arguments sérialisés)
 *
 * Retourne 0 si OK, -1 en cas d'erreur.
 */
static int create_task_simple_on_disk(const char *tasks_root,uint64_t id,const timing *ti,const arguments *args){
    if (!tasks_root || !ti || !args) return -1;

    char task_dir[PATH_MAX];
    char cmd_dir[PATH_MAX];
    char timing_path[PATH_MAX];
    char type_path[PATH_MAX];
    char argv_path[PATH_MAX];

    snprintf(task_dir, sizeof(task_dir), "%s/%lu", tasks_root, (unsigned long)id);
    snprintf(cmd_dir, sizeof(cmd_dir), "%s/cmd", task_dir);

    snprintf(timing_path, sizeof(timing_path), "%s/timing", task_dir);
    snprintf(type_path, sizeof(type_path), "%s/type", cmd_dir);
    snprintf(argv_path, sizeof(argv_path), "%s/argv", cmd_dir);

    /* 1) Crée tasks_root/<id>/ puis tasks_root/<id>/cmd */
    if (mkdir(task_dir, 0777) < 0) {
        perror("mkdir task_dir");
        return -1;
    }
    if (mkdir(cmd_dir, 0777) < 0) {
        perror("mkdir cmd_dir");
        rm_rf(task_dir);
        return -1;
    }

    /* 2) Écrit timing */
    int fd = open(timing_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open timing");
        rm_rf(task_dir);
        return -1;
    }
    if (write_timing(fd, ti) < 0) {
        close(fd);
        rm_rf(task_dir);
        return -1;
    }
    close(fd);

    /* 3) Écrit cmd/type = TYPE_SIMPLE ('SI') */
    fd = open(type_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open type");
        rm_rf(task_dir);
        return -1;
    }
    write_uint16(fd, TYPE_SIMPLE);
    close(fd);

    /* 4) Écrit cmd/argv = arguments sérialisés */
    fd = open(argv_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open argv");
        rm_rf(task_dir);
        return -1;
    }
    if (serialize_arguments(fd, args) < 0) {
        close(fd);
        rm_rf(task_dir);
        return -1;
    }
    close(fd);

    return 0;
}





/*
 * mkdir_p(path, mode)
 * -------------------
 * Reproduit le comportement de "mkdir -p".
 *
 * Objectif dans ce projet :
 * - Au démarrage, erraid doit pouvoir créer RUN_DIR/tasks et PIPES_DIR
 *   même si RUN_DIR (ou un parent) n'existe pas encore.
 *
 * Principe :
 * - On copie le chemin dans un buffer modifiable.
 * - On parcourt la chaîne et à chaque '/', on coupe temporairement la
 *   chaîne pour créer le dossier intermédiaire.
 * - On ignore EEXIST (le dossier existe déjà), car c'est normal au redémarrage.
 */
static int mkdir_p(const char *path, mode_t mode)
{
    char tmp[PATH_MAX];
    size_t len;

    /* path doit être non NULL */
    if (!path) return -1;

    /* on vérifie que path rentre dans tmp */
    len = strnlen(path, sizeof(tmp));
    if (len == 0 || len >= sizeof(tmp)) return -1;

    /* on copie dans un buffer modifiable */
    memcpy(tmp, path, len);
    tmp[len] = '\0';

    /* On parcourt tmp et on crée chaque composant du chemin.*/
   
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';  /* coupe le chemin ici (dossier intermédiaire) */

            if (mkdir(tmp, mode) < 0 && errno != EEXIST)
                return -1;  /* erreur réelle */

            *p = '/';   /* restaure le '/' pour continuer le parcours */
        }
    }
    /* créer le dossier final */
    if (mkdir(tmp, mode) < 0 && errno != EEXIST)
        return -1;

    return 0;
}






/* Recherche une tâche par son ID dans erraid e.
 * Retourne un pointeur vers la tâche si trouvée, NULL sinon.
 */
static task *find_task_by_id(const erraid *e, uint64_t id)
{
    if (!e || !e->tasks) return NULL;
    for (size_t i = 0; i < e->count; i++) {
        if (e->tasks[i] && e->tasks[i]->id == id) return e->tasks[i];
    }
    return NULL;
}
/**
 * Copie un fichier source vers une destination.
 * Retourne 0 si OK, -1 en cas d'erreur.
 */
static int copy_file_fd(const char *src, const char *dst)
{
    int in = open(src, O_RDONLY);
    if (in < 0) return -1;

    int out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (out < 0) { close(in); return -1; }

    char buf[4096];
    for (;;) {
        ssize_t r = read(in, buf, sizeof(buf));
        if (r < 0) {
            if (errno == EINTR) continue;
            close(in); close(out);
            return -1;
        }
        if (r == 0) break;

        ssize_t off = 0;
        while (off < r) {
            ssize_t w = write(out, buf + off, (size_t)(r - off));
            if (w < 0) {
                if (errno == EINTR) continue;
                close(in); close(out);
                return -1;
            }
            off += w;
        }
    }

    close(in);
    close(out);
    return 0;
}

/* Copie le contenu de src_dir dans dst_dir (dst_dir existe déjà) */
static int copy_dir_contents(const char *src_dir, const char *dst_dir)
{
    DIR *d = opendir(src_dir);
    if (!d) return -1;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, ".."))
            continue;

        char src_path[PATH_MAX];
        char dst_path[PATH_MAX];
        snprintf(src_path, sizeof(src_path), "%s/%s", src_dir, ent->d_name);
        snprintf(dst_path, sizeof(dst_path), "%s/%s", dst_dir, ent->d_name);

        struct stat st;
        if (lstat(src_path, &st) < 0) { closedir(d); return -1; }

        if (S_ISDIR(st.st_mode)) {
            if (mkdir(dst_path, 0777) < 0) { closedir(d); return -1; }
            if (copy_dir_contents(src_path, dst_path) < 0) { closedir(d); return -1; }
        } else if (S_ISREG(st.st_mode)) {
            if (copy_file_fd(src_path, dst_path) < 0) { closedir(d); return -1; }
        } else {
            closedir(d);
            return -1;
        }
    }

    closedir(d);
    return 0;
}
/* Crée sur le disque une tâche de type SEQUENCE avec l'ID donné,
 * le timing et les IDs des sous-tâches fournies.
 *
 * Structure des dossiers/fichiers créés :
 * tasks_root/<new_id>/
 *   timing          (timing sérialisé)
 *   cmd/
 *     type         (uint16 TYPE_SEQUENCE)
 *     0/          (copie du cmd de la tâche ids[0])
 *     1/          (copie du cmd de la tâche ids[1])
 *     ...
 *     n-1/        (copie du cmd de la tâche ids[n-1])
 *
 * Retourne 0 si OK, -1 en cas d'erreur.
 */
static int create_task_sequence_on_disk(const char *tasks_root,
                                        uint64_t new_id,
                                        const timing *ti,
                                        const uint64_t *ids,
                                        uint32_t n){
    char task_dir[PATH_MAX];
    char cmd_dir[PATH_MAX];
    char timing_path[PATH_MAX];
    char type_path[PATH_MAX];

    snprintf(task_dir, sizeof(task_dir), "%s/%lu", tasks_root, (unsigned long)new_id);
    snprintf(cmd_dir, sizeof(cmd_dir), "%s/cmd", task_dir);
    snprintf(timing_path, sizeof(timing_path), "%s/timing", task_dir);
    snprintf(type_path, sizeof(type_path), "%s/type", cmd_dir);

    /* new_id doit créer un dossier neuf */
    if (mkdir(task_dir, 0777) < 0) return -1;
    if (mkdir(cmd_dir, 0777) < 0) { rm_rf(task_dir); return -1; }

    /* timing */
    int fd = open(timing_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { rm_rf(task_dir); return -1; }
    if (write_timing(fd, ti) < 0) { close(fd); rm_rf(task_dir); return -1; }
    close(fd);

    /* cmd/type = SQ */
    fd = open(type_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { rm_rf(task_dir); return -1; }
    write_uint16(fd, TYPE_SEQUENCE);
    close(fd);

    /* cmd/0..cmd/n-1 + copie des anciens cmd */
    for (uint32_t i = 0; i < n; i++) {
        char dst_sub[PATH_MAX];
        char src_cmd[PATH_MAX];

        snprintf(dst_sub, sizeof(dst_sub), "%s/%u", cmd_dir, i);
        snprintf(src_cmd, sizeof(src_cmd), "%s/%lu/cmd", tasks_root, (unsigned long)ids[i]);

        if (mkdir(dst_sub, 0777) < 0) { rm_rf(task_dir); return -1; }
        if (copy_dir_contents(src_cmd, dst_sub) < 0) { rm_rf(task_dir); return -1; }
    }

    return 0;
}

/* Crée sur le disque une tâche de type SEQUENCE avec l'ID donné,
 * le timing et les IDs des sous-tâches fournies.
 *
 * Structure des dossiers/fichiers créés :
 * tasks_root/<new_id>/
 *   timing          (timing sérialisé)
 *   cmd/
 *     type         (uint16 TYPE_SEQUENCE)
 *     0/          (copie du cmd de la tâche ids[0])
 *     1/          (copie du cmd de la tâche ids[1])
 *     ...
 *     n-1/        (copie du cmd de la tâche ids[n-1])
 *
 * Retourne 0 si OK, -1 en cas d'erreur.
 */
static int create_task_pipeline_on_disk(const char *tasks_root,
                                        uint64_t new_id,
                                        const timing *ti,
                                        const uint64_t *ids,
                                        uint32_t n)
{
    char task_dir[PATH_MAX];
    char cmd_dir[PATH_MAX];
    char timing_path[PATH_MAX];
    char type_path[PATH_MAX];

    snprintf(task_dir, sizeof(task_dir), "%s/%lu", tasks_root, (unsigned long)new_id);
    snprintf(cmd_dir, sizeof(cmd_dir), "%s/cmd", task_dir);
    snprintf(timing_path, sizeof(timing_path), "%s/timing", task_dir);
    snprintf(type_path, sizeof(type_path), "%s/type", cmd_dir);

    if (mkdir(task_dir, 0777) < 0) return -1;
    if (mkdir(cmd_dir, 0777) < 0) { rm_rf(task_dir); return -1; }

    int fd = open(timing_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { rm_rf(task_dir); return -1; }
    if (write_timing(fd, ti) < 0) { close(fd); rm_rf(task_dir); return -1; }
    close(fd);

    fd = open(type_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { rm_rf(task_dir); return -1; }
    write_uint16(fd, TYPE_PIPELINE);   /* <-- à avoir dans Protocole.h */
    close(fd);

    for (uint32_t i = 0; i < n; i++) {
        char dst_sub[PATH_MAX];
        char src_cmd[PATH_MAX];

        snprintf(dst_sub, sizeof(dst_sub), "%s/%u", cmd_dir, i);
        snprintf(src_cmd, sizeof(src_cmd), "%s/%lu/cmd", tasks_root, (unsigned long)ids[i]);

        if (mkdir(dst_sub, 0777) < 0) { rm_rf(task_dir); return -1; }
        if (copy_dir_contents(src_cmd, dst_sub) < 0) { rm_rf(task_dir); return -1; }
    }

    return 0;
}
/* Crée sur le disque une tâche de type IF avec l'ID donné,
 * le timing et les IDs des sous-tâches fournies.
 *
 * Structure des dossiers/fichiers créés :
 * tasks_root/<new_id>/
 *   timing          (timing sérialisé)
 *   cmd/
 *     type         (uint16 TYPE_IF)
 *     0/          (copie du cmd de la tâche ids[0])
 *     1/          (copie du cmd de la tâche ids[1])
 *     [2/]        (copie du cmd de la tâche ids[2] si n==3)
 *
 * Retourne 0 si OK, -1 en cas d'erreur.
 */
static int create_task_if_on_disk(const char *tasks_root,
                                  uint64_t new_id,
                                  const timing *ti,
                                  const uint64_t *ids,
                                  uint32_t n)
{
    /* n doit être 2 ou 3 : (if cmd1 then cmd2 [else cmd3]) */
    if (n != 2 && n != 3) return -1;

    char task_dir[PATH_MAX];
    char cmd_dir[PATH_MAX];
    char timing_path[PATH_MAX];
    char type_path[PATH_MAX];

    snprintf(task_dir, sizeof(task_dir), "%s/%lu", tasks_root, (unsigned long)new_id);
    snprintf(cmd_dir, sizeof(cmd_dir), "%s/cmd", task_dir);
    snprintf(timing_path, sizeof(timing_path), "%s/timing", task_dir);
    snprintf(type_path, sizeof(type_path), "%s/type", cmd_dir);

    if (mkdir(task_dir, 0777) < 0) return -1;
    if (mkdir(cmd_dir, 0777) < 0) { rm_rf(task_dir); return -1; }

    int fd = open(timing_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { rm_rf(task_dir); return -1; }
    if (write_timing(fd, ti) < 0) { close(fd); rm_rf(task_dir); return -1; }
    close(fd);

    fd = open(type_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { rm_rf(task_dir); return -1; }
    write_uint16(fd, TYPE_IF);         /* <-- à avoir dans Protocole.h */
    close(fd);

    for (uint32_t i = 0; i < n; i++) {
        char dst_sub[PATH_MAX];
        char src_cmd[PATH_MAX];

        snprintf(dst_sub, sizeof(dst_sub), "%s/%u", cmd_dir, i);
        snprintf(src_cmd, sizeof(src_cmd), "%s/%lu/cmd", tasks_root, (unsigned long)ids[i]);

        if (mkdir(dst_sub, 0777) < 0) { rm_rf(task_dir); return -1; }
        if (copy_dir_contents(src_cmd, dst_sub) < 0) { rm_rf(task_dir); return -1; }
    }

    return 0;
}



 


