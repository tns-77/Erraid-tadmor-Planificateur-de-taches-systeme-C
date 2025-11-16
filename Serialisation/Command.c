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

     //Commande simple : lire argv 
    if (be16toh(type) == TYPE_SIMPLE) {

        snprintf(path, sizeof(path), "%s/argv", dir);
        make_arguments_path(path, &cmd->args);
            
        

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
                if (sub) {
                    // Copier champ par champ pour éviter shallow copy
                    cmd->cmds[index].type = sub->type;
                    cmd->cmds[index].nb_cmds = sub->nb_cmds;
                    cmd->cmds[index].cmds = sub->cmds;   // juste le pointeur
                    cmd->cmds[index].args = sub->args;   // juste le contenu
                    free(sub); // ok, car champs internes restent valides
                    index++;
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




