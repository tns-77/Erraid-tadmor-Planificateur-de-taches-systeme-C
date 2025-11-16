#include <stdio.h>
#include <stdlib.h>
#include "Command.h"


/**
 * Programme de test pour charger et afficher une commande.
 * Usage :
 *   ./test_command <path_to_cmd_directory>
 */
int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <path_to_cmd_directory>\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *cmd_path = argv[1];

    // Charger la commande depuis le répertoire donné
    command *cmd = command_load_from_directory(cmd_path);
    if (!cmd) {
        fprintf(stderr, "Erreur : impossible de charger la commande depuis %s\n", cmd_path);
        return EXIT_FAILURE;
    }

    // Afficher la structure de la commande
    print_command_tree(cmd);

    // Libérer la mémoire
    if (command_free(cmd) != 0) {
        fprintf(stderr, "Erreur lors de la libération de la commande\n");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}