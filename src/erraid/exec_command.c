// exec_command.c

#include "../Serialisation/Command.h"
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>

/**
 * Exécute une commande SI elle est simple (TYPE_SIMPLE).
 *
 * - cmd doit pointer vers une command valide.
 * - stdout_path / stderr_path :
 *      - si NULL → on laisse hériter (pas de redirection)
 *      - sinon → on redirige vers le fichier (créé/tronqué)
 *
 * Retour :
 *  - code de retour du fils si execvp réussit,
 *  - -1 en cas d'erreur (fork, exec, wait, ou commande non simple).
 */
int run_command_if_simple(const command *cmd,
                          const char *stdout_path,
                          const char *stderr_path)
{
    if (cmd == NULL) {
        fprintf(stderr, "run_command_if_simple : cmd NULL\n");
        return -1;
    }

    if (cmd->type != TYPE_SIMPLE) {
        fprintf(stderr, "run_command_if_simple : commande non simple\n");
        return -1;
    }

    const arguments *args = &cmd->args;

    if (args->argc == 0 || args->argv == NULL ||
        args->argv[0] == NULL || args->argv[0]->data == NULL) {
        fprintf(stderr, "run_command_if_simple : arguments invalides\n");
        return -1;
    }

    // Construction du tableau char *argv[] pour execvp
    char **argv = calloc(args->argc + 1, sizeof(char *));
    if (!argv) {
        perror("calloc");
        return -1;
    }

    for (uint32_t i = 0; i < args->argc; i++) {
        if (args->argv[i] && args->argv[i]->data) {
            argv[i] = (char *) args->argv[i]->data;  // String->data déjà \0-terminé
        } else {
            argv[i] = NULL;
        }
    }
    argv[args->argc] = NULL; // terminator pour execvp

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        free(argv);
        return -1;
    }

    if (pid == 0) {
        // Processus fils : redirections + exec

        // Redirection stdout
        if (stdout_path != NULL) {
            int fd_out = open(stdout_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd_out < 0) {
                perror("open stdout");
                _exit(-1);
            }
            if (dup2(fd_out, STDOUT_FILENO) < 0) {
                perror("dup2 stdout");
                close(fd_out);
                _exit(-1);
            }
            close(fd_out);
        }

        // Redirection stderr
        if (stderr_path != NULL) {
            int fd_err = open(stderr_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd_err < 0) {
                perror("open stderr");
                _exit(-1);
            }
            if (dup2(fd_err, STDERR_FILENO) < 0) {
                perror("dup2 stderr");
                close(fd_err);
                _exit(-1);
            }
            close(fd_err);
        }

        // Remplacement du processus
        execvp(argv[0], argv);
        // Si on revient ici, exec a échoué
        perror("execvp");
        _exit(-1);
    }

    // Processus père : attendre le fils
    int status;
    int ret = -1;

    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
        ret = -1;
    } else {
        if (WIFEXITED(status)) {
            ret = WEXITSTATUS(status);
        } else {
            // terminé par signal ou autre
            ret = -1;
        }
    }

    free(argv);
    return ret;
}