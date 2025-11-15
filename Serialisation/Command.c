#include "Command.h"
#include "integers.h"
#include <stdlib.h>
#include <unistd.h>
#include <asm-generic/fcntl.h>
#include <dirent.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include <linux/limits.h>
#include <sys/stat.h>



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

    /* Lire le type (dans dir/type) */

    snprintf(path, sizeof(path), "%s/type", dir);
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        free(cmd);
        return NULL;
    }

    uint16_t type;
    read(fd, &type, sizeof(type));
    close(fd);

    cmd->type = be16toh(type);

    /* Commande simple : lire argv */
    if (type == TYPE_SIMPLE) {

        snprintf(path, sizeof(path), "%s/argv", dir);
        fd = open(path, O_RDONLY);

        if (fd >= 0) {
            make_arguments_fd(fd, cmd->args);
            close(fd);
        }

        cmd->nb_cmds = 0;
        cmd->cmds = NULL;
        return cmd;
    }

    /* Commande complexe : */

    DIR *d = opendir(dir);
    if (!d) return cmd;

    struct dirent *ent;
    size_t count = 0;

    /* Compter les sous-dossiers numériques  */
    while ((ent = readdir(d)) != NULL) {

        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, ".."))
            continue;

        /* construire chemin complet */
        snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);

        struct stat st;
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {

            if (isdigit(ent->d_name[0]))
                count++;
        }
    }

    closedir(d);

    cmd->nb_cmds = count;
    cmd->cmds = calloc(count, sizeof(command));
    if  (!cmd->cmds) {
        free(cmd);
        return NULL;
    }   

    d = opendir(dir);
    size_t index = 0;

    while ((ent = readdir(d)) != NULL) {

        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, ".."))
            continue;

        snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);

        struct stat st;
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {

            if (isdigit(ent->d_name[0])) {

                char subpath[PATH_MAX];
                snprintf(subpath, sizeof(subpath), "%s/%s", dir, ent->d_name);

                /* chargement récursif */
                command *sub = command_load_from_directory(subpath);

                /* copie par valeur dans le tableau */
                cmd->cmds[index++] = *sub;
                free(sub);
            }
        }
    }

    closedir(d);
    return cmd;
}



/*
Libère une structure command et ses sous-commandes récursivement.
Retourne 0 si tout s'est bien passé, -1 en cas d'erreur.*/
int command_free(command *cmd)
{
    if (!cmd) return -1;  
    int ret = 0;

    if (cmd->type == TYPE_SIMPLE) {
        if (arguments_free(cmd->args) != 0) {  
            ret = -1;
        }
    } else {
        for (uint32_t i = 0; i < cmd->nb_cmds; i++) {
            if (command_free(&cmd->cmds[i]) != 0) {
                ret = -1;  
            }
        }
        free(cmd->cmds);
    }

    free(cmd);
    return ret;
}


