#include "Command.h"
#include "integers.h"
#include <stdlib.h>
#include <unistd.h>
#include <dirent.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include <sys/stat.h>
#include <stdio.h>     
#include <fcntl.h>      
#include <unistd.h>
#include <linux/limits.h>

typedef struct {
    uint32_t num;
    char name[NAME_MAX + 1];
} subdir_t;

/**
 * Compare deux sous-dossiers en fonction de leur numéro.
 * Utilisé pour trier les sous-dossiers numériques lors du chargement d'une commande composite.
 * Retour :
 *   -1 si a < b
 *    1 si a > b
 *    0 si a == b
 */
static int cmp_subdir(const void *a, const void *b) {
    const subdir_t *sa = (const subdir_t *)a;
    const subdir_t *sb = (const subdir_t *)b;
    if (sa->num < sb->num) return -1;
    if (sa->num > sb->num) return 1;
    return 0;
}

/**
 * Charge récursivement une commande à partir d’un répertoire "cmd".
 * Fonctionnement :
 *   1. Lire "type"
 *   2. Si TYPE_SIMPLE → lire "argv"
 *   3. Sinon :
 *        - parcourir les sous-dossiers dont le nom commence par un chiffre
 *        - vérifier qu’il s’agit réellement de répertoires via stat()
 *        - charger récursivement chaque sous-commande
 *
 * Remarques :
 *   - "." et ".." sont ignorés
 *   - récursion directe : chaque sous-dossier est une sous-commande
 */

command *command_load_from_directory(const char *dir){
    char path[PATH_MAX];
    command *cmd = calloc(1, sizeof(command));
    if (!cmd) return NULL;

    /* Lire le type (dans dir/type) */

    snprintf(path, sizeof(path), "%s/type", dir);
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        free(cmd);
        return NULL;
    }

    uint16_t type_be;
    if (read(fd, &type_be, sizeof(type_be)) != sizeof(type_be)) {
        close(fd);
        free(cmd);
        return NULL;
    }
    close(fd);

    cmd->type = be16toh(type_be);

    // Commande simple : lire argv 
    if (cmd->type == TYPE_SIMPLE) {

        snprintf(path, sizeof(path), "%s/argv", dir);
        if (make_arguments_path(path, &cmd->args) != 0) {
            free(cmd);
            return NULL;
        }
        cmd->nb_cmds = 0;
        cmd->cmds = NULL;
        return cmd;
    }

    /* Commande complexe : */

    DIR *d = opendir(dir);
    if (!d) {
        free(cmd);
        return NULL;
    }

    struct dirent *ent;
    size_t count = 0;

    /* 1ère passe : trouver le plus grand index numérique */
    while ((ent = readdir(d)) != NULL) {

        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) {
            continue;
        }

        snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);

        char *endptr = NULL;
        unsigned long id_ul = strtoul(ent->d_name, &endptr, 10);
        if (*ent->d_name == '\0' || *endptr != '\0'){
            continue;
        }

        struct stat st;
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
            (void)id_ul; /* juste pour valider le parsing */
            count++;
        }
    }

    closedir(d);

    cmd->nb_cmds = (uint32_t)count;
    if (count == 0) {
        cmd->cmds = NULL;
        return cmd;
    }
    cmd->cmds = calloc(cmd->nb_cmds, sizeof(command));
    if (!cmd->cmds) {
        free(cmd);
        return NULL;
    }

    subdir_t *subs = calloc(count, sizeof(subdir_t));
    if (!subs) {
        free(cmd->cmds);
        free(cmd);
        return NULL;
    }

    d = opendir(dir);
    if (!d) {
        free(subs);
        free(cmd->cmds);
        free(cmd);
        return NULL;
    }

    size_t index = 0;
    while ((ent = readdir(d)) != NULL) {

        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, ".."))
            continue;

        snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);

        char *endptr = NULL;
        unsigned long id_ul = strtoul(ent->d_name, &endptr, 10);
        if (*ent->d_name == '\0' || *endptr != '\0')
            continue;

        struct stat st;
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
            if (index >= count) break;
            subs[index].num = (uint32_t)id_ul;
            strncpy(subs[index].name, ent->d_name, NAME_MAX);
            subs[index].name[NAME_MAX] = '\0';
            index++;
        }
    }

    closedir(d);

    qsort(subs, count, sizeof(subdir_t), cmp_subdir);

    for (size_t i = 0; i < count; i++) {
        char subpath[PATH_MAX];
        snprintf(subpath, sizeof(subpath), "%s/%s", dir, subs[i].name);

        command *sub = command_load_from_directory(subpath);
        if (!sub) {
            free(subs);
            command_free(cmd);
            return NULL;
        }

        cmd->cmds[i] = *sub;
        free(sub);
    }

    free(subs);
    return cmd;
}



/**
 * Libère récursivement la mémoire des sous-commandes d'une commande composite.
 * Fonctionnement :
 *   - Si TYPE_SIMPLE → libère les arguments
 *   - Si composite → appelle récursivement sur chaque sous-commande et libère le tableau cmds
 * Retour :
 *   0 si succès, -1 si cmd est NULL
 */
static int  command_free_rec(command *cmd) {
    if (!cmd) return -1 ;

    if (cmd->type == TYPE_SIMPLE) {
        arguments_free(&cmd->args);
    } else {
        for (uint32_t i = 0; i < cmd->nb_cmds; i++) {
            command_free_rec(&cmd->cmds[i]);
        }
        free(cmd->cmds);
        cmd->cmds = NULL;
        cmd->nb_cmds = 0;
    }
    return 0 ;  
}
/**
 * Libère complètement une commande et toutes ses sous-commandes.
 * Fonctionnement :
 *   - appelle command_free_rec pour libérer le contenu
 *   - libère la structure cmd elle-même
 * Retour :
 *   0 si succès, -1 si cmd est NULL
 */
int command_free(command *cmd) {
    if (!cmd) return -1 ;

    int res = command_free_rec(cmd);
    free(cmd);
    return res;
}

/**
 * Affiche récursivement une commande dans le terminal avec indentation
 * pour montrer la hiérarchie.  
 * - Les commandes simples affichent leurs arguments et NB_CMDS=0.
 * - Les commandes composites affichent NB_CMDS et récursivement leurs sous-commandes.
 */
void print_command(const command *cmd, int level) {
    if (!cmd) return;

    for (int i = 0; i < level; i++) printf("  ");

    // afficher le type et nombre de sous-commandes
    switch(cmd->type) {
        case TYPE_SIMPLE:   printf("TYPE=SI NB_CMDS=%u\n", cmd->nb_cmds); break;
        case TYPE_SEQUENCE: printf("TYPE=SQ NB_CMDS=%u\n", cmd->nb_cmds); break;
        case TYPE_PIPELINE: printf("TYPE=PL NB_CMDS=%u\n", cmd->nb_cmds); break;
        case TYPE_IF:       printf("TYPE=IF NB_CMDS=%u\n", cmd->nb_cmds); break;
        default:            printf("TYPE=UNKNOWN (%04x) NB_CMDS=%u\n", cmd->type, cmd->nb_cmds);
    }

    if (cmd->type == TYPE_SIMPLE) {
        for (int i = 0; i < level; i++) printf("  ");
        print_arguments(&cmd->args);
    } else {
        for (uint32_t i = 0; i < cmd->nb_cmds; i++) {
            print_command(&cmd->cmds[i], level + 1);
        }
    }
}

/**
 * Affiche une commande depuis la racine sans préciser de niveau.
 * Fonctionnement :
 *   - appelle print_command avec level = 0
 */
void print_command_tree(const command *cmd) {
    print_command(cmd, 0);
}

/**
 * Désérialise une commande depuis un descripteur de fichier et remplit la structure cmd.
 * Fonctionnement :
 *   - lit le type de la commande
 *   - si TYPE_SIMPLE → lit les arguments via make_arguments_fd
 *   - si composite → lit le nombre de sous-commandes et les désérialise récursivement
 * Retour :
 *   0 si succès, -1 si erreur
 */
int deserialize_command(int fd, command *cmd) {
    if (!cmd) {
        return -1;
    }

    memset(cmd, 0, sizeof(*cmd));

    uint16_t t = read_uint16(fd);
    if (t != TYPE_SIMPLE && t != TYPE_SEQUENCE && t != TYPE_PIPELINE && t != TYPE_IF) {
        return -1;
    }
    cmd->type = t;

    if (cmd->type == TYPE_SIMPLE) {
        if (make_arguments_fd(fd, &cmd->args) < 0) {
            return -1;
        }
        return 0;
    }

    cmd->nb_cmds = read_uint32(fd);
    if (cmd->nb_cmds == 0) {
        cmd->cmds = NULL;
        return 0;
    }

    cmd->cmds = calloc(cmd->nb_cmds, sizeof(command));
    if (!cmd->cmds) {
        return -1;
    }

    for (uint32_t i = 0; i < cmd->nb_cmds; i++) {
        if (deserialize_command(fd, &cmd->cmds[i]) < 0) {
            for (uint32_t j = 0; j < i; j++) {
                command_free_rec(&cmd->cmds[j]);
            }
            free(cmd->cmds);
            cmd->cmds = NULL;
            cmd->nb_cmds = 0;
            return -1;
        }
    }
    return 0;
}

/**
 * Sérialise une commande  cmd vers un descripteur de fichier fd .
 * Fonctionnement :
 *   - écrit le type de la commande
 *   - si TYPE_SIMPLE → sérialise les arguments
 *   - si composite → écrit le nombre de sous-commandes et les sérialise récursivement
 * Retour :
 *   0 si succès, -1 si erreur
 */
int serialize_command(int fd, const command *cmd) {
    if (!cmd) return -1;

    uint16_t be_type = htobe16(cmd->type);

    // TYPE
    if (write(fd, &be_type, 2) != 2)
        return -1;

    // Commande simple
    if (cmd->type == TYPE_SIMPLE) {
        return serialize_arguments(fd, &cmd->args);
    }

    // Composite
    uint32_t be_n = htobe32(cmd->nb_cmds);

    if (write(fd, &be_n, 4) != 4)
        return -1;

    for (uint32_t i = 0; i < cmd->nb_cmds; i++) {
        if (serialize_command(fd, &cmd->cmds[i]) < 0)
            return -1;
    }

    return 0;
}
