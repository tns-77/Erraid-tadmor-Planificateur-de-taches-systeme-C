#include "Exec_command.h"
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>

/**
 * Exécute une commande simple (TYPE_SIMPLE) en utilisant
 * directement des descripteurs ouverts (fd_out / fd_err).
 *
 * - fd_out / fd_err :
 *      - si >= 0 → dup2 dessus
 *      - si < 0  → on laisse hériter (pas de redirection)
 */
static int run_simple_with_fds(const command *cmd, int fd_out, int fd_err)
{
    if (!cmd || cmd->type != TYPE_SIMPLE) {
        fprintf(stderr, "run_simple_with_fds : commande non simple ou NULL\n");
        return -1;
    }

    const arguments *args = &cmd->args;

    if (args->argc == 0 || args->argv == NULL || args->argv[0] == NULL || args->argv[0]->data == NULL) {
        fprintf(stderr, "run_simple_with_fds : arguments invalides\n");
        return -1;
    }

    char **argv = calloc(args->argc + 1, sizeof(char *));
    if (argv == NULL) {
        perror("calloc");
        return -1;
    }

    for (uint32_t i = 0; i < args->argc; i++) {
        if (args->argv[i] && args->argv[i]->data) {
            argv[i] = (char *) args->argv[i]->data;
        } else {
            argv[i] = NULL;
        }
    }
    argv[args->argc] = NULL;

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        free(argv);
        return -1;
    }
    // Processus fils
    if (pid == 0) {
        if (fd_out >= 0) {
            if (dup2(fd_out, STDOUT_FILENO) < 0) {
                perror("dup2 stdout");
                _exit(-1);
            }
        }
        if (fd_err >= 0) {
            if (dup2(fd_err, STDERR_FILENO) < 0) {
                perror("dup2 stderr");
                _exit(-1);
            }
        }
        execvp(argv[0], argv);
        perror("execvp");
        _exit(-1);
    }

    // Processus père
    int status;
    int ret = -1;

    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
    } else {
        if (WIFEXITED(status)) {
            ret = WEXITSTATUS(status);
        } else {
            ret = -1;
        }
    }

    free(argv);
    return ret;
}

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

    int fd_out = -1, fd_err = -1;

    if (stdout_path != NULL) {
        fd_out = open(stdout_path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644);
        if (fd_out < 0) {
            perror("open");
            return -1;
        }
    }

    if (stderr_path != NULL) {
        fd_err = open(stderr_path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644);
        if (fd_err < 0) {
            perror("open");
            if (fd_out >= 0) close(fd_out);
            return -1;
        }
    }

    int ret = run_simple_with_fds(cmd, fd_out, fd_err);

    if (fd_out >= 0) close(fd_out);
    if (fd_err >= 0) close(fd_err);

    return ret;
}

/**
 * Exécute une commande complexe (ou simple) en réutilisant
 * les descripteurs fd_out / fd_err fournis.
 *
 * - Si cmd->type == TYPE_SIMPLE → délègue à run_simple_with_fds
 * - Sinon → traite TYPE_SEQUENCE, TYPE_PIPELINE, TYPE_IF, etc.
 */
static int run_complex_with_fds(const command *cmd, int fd_out, int fd_err)
{
    if (cmd == NULL) {
        fprintf(stderr, "run_complex_with_fds : commande NULL\n");
        return -1;
    }

    /* Si la commande est simple, on la lance directement avec les fds */
    if (cmd->type == TYPE_SIMPLE) {
        return run_simple_with_fds(cmd, fd_out, fd_err);
    }

    if (cmd->nb_cmds == 0 || cmd->cmds == NULL) {
        fprintf(stderr, "run_complex_with_fds : commande complexe sans sous-commandes\n");
        return -1;
    }

    switch (cmd->type) {

        case TYPE_SEQUENCE: {
            int last_ret = 0;

            for (uint32_t i = 0; i < cmd->nb_cmds; i++) {
                const command *sub = &cmd->cmds[i];

                 if (sub->type == TYPE_SIMPLE && sub->args.argc > 0 && sub->args.argv[0]) {

    const char *cmd0 = sub->args.argv[0]->data
                       ? (const char *) sub->args.argv[0]->data
                       : "(null)";

    fprintf(stderr, "[SEQ] Exécution cmd #%u : %s\n", i, cmd0);
}


                int ret;

                if (sub->type == TYPE_SIMPLE) {
                    ret = run_simple_with_fds(sub, fd_out, fd_err);
                } else {
                    /* Très important : on passe LES MÊMES fds */
                    ret = run_complex_with_fds(sub, fd_out, fd_err);
                }

                last_ret = ret;
            }
            return last_ret;
        }

        case TYPE_PIPELINE:
            fprintf(stderr, "run_complex_with_fds : TYPE_PIPELINE non implémenté (jalon 1)\n");
            errno = ENOSYS;
            return -1;

        case TYPE_IF:
            fprintf(stderr, "run_complex_with_fds : TYPE_IF non implémenté (jalon 1)\n");
            errno = ENOSYS;
            return -1;

        default:
            fprintf(stderr, "run_complex_with_fds : type inconnu 0x%04x\n", cmd->type);
            errno = EINVAL;
            return -1;
    }
}


int run_command_if_complexe(const command *cmd,
                            const char *stdout_path,
                            const char *stderr_path)
{
    if (cmd == NULL) {
        fprintf(stderr, "run_command_if_complexe : commande NULL\n");
        return -1;
    }

    /* Si c’est simple, on laisse run_command_if_simple gérer l’ouverture */
    if (cmd->type == TYPE_SIMPLE) {
        return run_command_if_simple(cmd, stdout_path, stderr_path);
    }

    int fd_out = -1, fd_err = -1;

    /* On ouvre UNE fois pour toute la commande complexe */
    if (stdout_path != NULL) {
        fd_out = open(stdout_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd_out < 0) {
            perror("open stdout");
            return -1;
        }
    }

    if (stderr_path != NULL) {
        fd_err = open(stderr_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd_err < 0) {
            perror("open stderr");
            if (fd_out >= 0) close(fd_out);
            return -1;
        }
    }

    switch (cmd->type) {

    case TYPE_SEQUENCE: {
            int fd_out = -1, fd_err = -1;

            if (stdout_path != NULL) {
                fd_out = open(stdout_path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644);
                if (fd_out < 0) {
                    perror("open");
                    return -1;
                }
            }

            if (stderr_path != NULL) {
                fd_err = open(stderr_path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644);
                if (fd_err < 0) {
                    perror("open");
                    if (fd_out >= 0) {
                        close(fd_out);
                    }
                    return -1;
                }
            }

            int last_ret = 0;

            for (uint32_t i = 0; i < cmd->nb_cmds; i++) {
                const command *sub = &cmd->cmds[i];
                int ret;
                if (sub->type == TYPE_SIMPLE) {
                    ret = run_simple_with_fds(sub, fd_out, fd_err);
                } else {
                    ret = run_command_if_complexe(sub, stdout_path, stderr_path);
                }
                last_ret = ret;
            }

            if (fd_out >= 0) close(fd_out);
            if (fd_err >= 0) close(fd_err);

            return last_ret;
        }
    }

    /* Toute la logique (SI/SQ + récursion) est dans run_complex_with_fds */
    int ret = run_complex_with_fds(cmd, fd_out, fd_err);

    if (fd_out >= 0) close(fd_out);
    if (fd_err >= 0) close(fd_err);

    return ret;
}