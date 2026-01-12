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
 * Libère complètement une commande et toutes ses sous-commandes.
 * Fonctionnement :
 *   - appelle command_free_rec pour libérer le contenu
 *   - libère la structure cmd elle-même
 * Retour :
 *   0 si succès, -1 si cmd est NULL
 */
int command_free(command *cmd);


/**
 * Affiche récursivement une commande dans le terminal avec indentation.
 * Fonctionnement :
 *   - affiche le type et le nombre de sous-commandes
 *   - pour les commandes simples, affiche les arguments
 *   - pour les commandes composites, appelle récursivement print_command sur chaque sous-commande
 */
void print_command_tree(const command *cmd);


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
command *command_load_from_directory(const char *dir);


/**
 * Désérialise une commande depuis un descripteur de fichier et remplit la structure cmd.
 * Fonctionnement :
 *   - lit le type de la commande
 *   - si TYPE_SIMPLE → lit les arguments via make_arguments_fd
 *   - si composite → lit le nombre de sous-commandes et les désérialise récursivement
 * Retour :
 *   0 si succès, -1 si erreur
 */
int deserialize_command(int fd, command *cmd);


/**
 * Sérialise une commande vers un descripteur de fichier.
 * Fonctionnement :
 *   - écrit le type de la commande
 *   - si TYPE_SIMPLE → sérialise les arguments
 *   - si composite → écrit le nombre de sous-commandes et les sérialise récursivement
 * Retour :
 *   0 si succès, -1 si erreur
 */
int serialize_command(int fd, const command *cmd) ;

#endif