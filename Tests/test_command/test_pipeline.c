#include "Command.h"
#include "Exec_command.h"
#include <stdio.h>
#include <stdlib.h>

int main() {
    // Créer les commandes simples
    command cmd1 = {0};
    cmd1.type = TYPE_SIMPLE;
    make_arguments_from_argv(&cmd1.args, (char *[]){"echo", "hello", NULL});

    command cmd2 = {0};
    cmd2.type = TYPE_SIMPLE;
    make_arguments_from_argv(&cmd2.args, (char *[]){"grep", "h", NULL});

    command cmd3 = {0};
    cmd3.type = TYPE_SIMPLE;
    make_arguments_from_argv(&cmd3.args, (char *[]){"wc", "-c", NULL});

    // Créer la pipeline
    command pipeline = {0};
    pipeline.type = TYPE_PIPELINE;
    pipeline.nb_cmds = 3;
    pipeline.cmds = calloc(3, sizeof(command));
    pipeline.cmds[0] = cmd1;
    pipeline.cmds[1] = cmd2;
    pipeline.cmds[2] = cmd3;

    // Exécuter la pipeline
    int ret = run_command_if_complexe(&pipeline, "stdout.txt", "stderr.txt");

    printf("Pipeline terminée avec code de retour = %d\n", ret);

    // Nettoyage
    command_free(&pipeline);

    return 0;
}
