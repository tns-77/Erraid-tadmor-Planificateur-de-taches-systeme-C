#ifndef COMMAND_H
#define COMMAND_H

#include <stdint.h>
#include "Arguments.h"

// Codes en big-endian pour les types
#define TYPE_SIMPLE   0x5349 // 'SI'
#define TYPE_SEQUENCE 0x5351 // 'SQ'
#define TYPE_PIPELINE 0x504C // 'PL'
#define TYPE_IF       0x4946 // 'IF'


typedef struct command {
    uint16_t type;        // 'SI', 'SQ', 'PL', 'IF'
    uint32_t nb_cmds;     // nb de sous-commandes si composite, 0 sinon
    struct command *cmds; // tableau de sous-commandes (valeurs), ou NULL si simple
    arguments args;       // arguments si commande simple
} command;



/**
 * Libère récursivement la mémoire interne d'une commande .*/
int command_free(command *cmd);
void print_command_tree(const command *cmd);


/*Charge récursivement une commande à partir d’un répertoire "cmd".*/
command *command_load_from_directory(const char *dir);

/*Affiche récursivement une commande dans le terminal avec indentation.*/
void print_command_tree(const command *cmd);

int deserialize_command(int fd, command *cmd);
/**
 * Sérialise une structure command.
 * Fonction récursive pour gérer SQ, PL et IF.
 * Retourne 0 en cas de succès, -1 en cas d'erreur.
 */
int serialize_command(int fd, const command *cmd) ;

#endif