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
    int num;
    char name[NAME_MAX + 1];
} subdir_t;

static int cmp_subdir(const void *a, const void *b) {
    const subdir_t *sa = (const subdir_t *)a;
    const subdir_t *sb = (const subdir_t *)b;
    return sa->num - sb->num;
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
        make_arguments_path(path, &cmd->args);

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
    uint32_t max_id = 0;
    int have_id = 0;

    /* 1ère passe : trouver le plus grand index numérique */
    while ((ent = readdir(d)) != NULL) {

        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, ".."))
            continue;

        snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);

        struct stat st;
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {

            if (isdigit((unsigned char)ent->d_name[0])) {
                char *endptr = NULL;
                unsigned long id_ul = strtoul(ent->d_name, &endptr, 10);
                if (*ent->d_name != '\0' && *endptr == '\0') {
                    uint32_t id = (uint32_t)id_ul;
                    if (!have_id || id > max_id) {
                        max_id = id;
                        have_id = 1;
                    }
                }
            }
        }
    }

    closedir(d);

    if (!have_id) {
        /* Pas de sous-commandes numériques : commande complexe vide */
        cmd->nb_cmds = 0;
        cmd->cmds = NULL;
        return cmd;
    }

    cmd->nb_cmds = max_id + 1;
    cmd->cmds = calloc(cmd->nb_cmds, sizeof(command));
    if (!cmd->cmds) {
        free(cmd);
        return NULL;
    }

    d = opendir(dir);
    if (!d) {
        free(cmd->cmds);
        free(cmd);
        return NULL;
    }
    size_t index = 0;

    while ((ent = readdir(d)) != NULL) {

        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, ".."))
            continue;

        snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);

        struct stat st;
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {

            if (isdigit((unsigned char)ent->d_name[0])) {

                char *endptr = NULL;
                unsigned long id_ul = strtoul(ent->d_name, &endptr, 10);
                if (*ent->d_name == '\0' || *endptr != '\0')
                    continue; // pas un entier pur

                uint32_t id = (uint32_t)id_ul;
                if (id >= cmd->nb_cmds)
                    continue; // sécurité au cas où

                char subpath[PATH_MAX];
                snprintf(subpath, sizeof(subpath), "%s/%s", dir, ent->d_name);

                /* chargement récursif */
                command *sub = command_load_from_directory(subpath);
                if (sub) {
                    cmd->cmds[id].type    = sub->type;
                    cmd->cmds[id].nb_cmds = sub->nb_cmds;
                    cmd->cmds[id].cmds    = sub->cmds;
                    cmd->cmds[id].args    = sub->args;
                    free(sub); // on ne libère que le conteneur
                }
            }
        }
    }
    
    closedir(d);
    return cmd;
}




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
 * Fonction de départ pour afficher une commande sans préciser de niveau.
 */
void print_command_tree(const command *cmd) {
    print_command(cmd, 0);
}




