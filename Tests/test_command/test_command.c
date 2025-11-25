#include <stdio.h>
#include <stdlib.h>
#include "../../src/Serialisation/Command.h"


/**
 * Programme de test pour charger et afficher une commande.
 * Usage :
 *   ./test_command <path_to_cmd_directory>
 */

void print_command2(const command *cmd, int indent) {
    if (!cmd) return;

    // indentation
    for (int i = 0; i < indent; i++) printf("  ");

    // afficher le type
    switch(cmd->type) {
        case TYPE_SIMPLE:   printf("TYPE: SI\n"); break;
        case TYPE_SEQUENCE: printf("TYPE: SQ\n"); break;
        case TYPE_PIPELINE: printf("TYPE: PL\n"); break;
        case TYPE_IF:       printf("TYPE: IF\n"); break;
        default:            printf("TYPE: UNKNOWN (%04x)\n", cmd->type);
    }

    if (cmd->type == TYPE_SIMPLE) {
        for (int i = 0; i < indent; i++) printf("  ");
        printf("ARGS: ");
        if (cmd->args.argc > 0) {
            for (uint32_t i = 0; i < cmd->args.argc; i++) {
                String *s = cmd->args.argv[i];
                printf("%.*s ", s->length, s->data);
            }
        }
        printf("\n");
    } else {
        for (uint32_t i = 0; i < cmd->nb_cmds; i++) {
            print_command2(&cmd->cmds[i], indent + 1);
        }
    }
}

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


    printf("Commande chargée depuis %s :\n", cmd_path);
    print_command2(cmd, 0);

    // Libérer la mémoire
    if (command_free(cmd) != 0) {
        fprintf(stderr, "Erreur lors de la libération de la commande\n");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}