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
 * Libère récursivement la mémoire interne d'une commande :
 * - free(cmd->cmds) si composite,
 * - arguments_free(&cmd->args) si simple.
 * Ne fait PAS free(cmd) lui-même.
 */
void command_free(command *cmd);

#endif