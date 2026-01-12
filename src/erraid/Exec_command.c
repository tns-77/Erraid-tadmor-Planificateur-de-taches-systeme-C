#include "Exec_command.h"
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
static void exec_simple_no_fork(const command *cmd);
static int exitcode_from_status(int status) {
    if (WIFEXITED(status)) {
        return (uint16_t)WEXITSTATUS(status);
    }
    return 0xFFFF; // signal, stop, etc.
}

/**
 * Exécute une commande simple (TYPE_SIMPLE) avec des descripteurs
 * déjà ouverts pour stdout et stderr.
 * - fd_out / fd_err >= 0 : redirige les sorties.
 * - fd_out / fd_err < 0 : laisse hériter les sorties du parent.
 * Retour : code de retour du processus fils ou -1 en cas d'erreur.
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
            close(fd_out);
        }
        if (fd_err >= 0) {
            if (dup2(fd_err, STDERR_FILENO) < 0) {
                perror("dup2 stderr");
                _exit(-1);
            }
            close(fd_err);
        }
        execvp(argv[0], argv);
        perror("execvp");
        _exit(127);
    }

    // Processus père
    int status;
    int ret = 0xFFFF;

    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
    } else {
        ret = exitcode_from_status(status);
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
        fd_out = open(stdout_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd_out < 0) {
            perror("open");
            return -1;
        }
    }

    if (stderr_path != NULL) {
        fd_err = open(stderr_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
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
            for (uint64_t i = 0; i < cmd->nb_cmds; i++) {
                last_ret = run_complex_with_fds(&cmd->cmds[i], fd_out, fd_err);
            }
            return last_ret;
        }

        case TYPE_PIPELINE: {
            int n = (int)cmd->nb_cmds;
            if (n < 2) {
                fprintf(stderr, "Pipeline doit avoir au moins 2 commandes\n");
                errno = EINVAL;
                return -1;
            }

            int pipes[n-1][2];
            pid_t pids[n];

            for (int i = 0; i < n-1; i++) {
                if (pipe(pipes[i]) < 0) {
                    perror("pipe");
                    for (int j = 0; j < i; j++) {
                        close(pipes[j][0]);
                        close(pipes[j][1]);
                    }
                    return -1;
                }
            }

            for (int i = 0; i < n; i++) {
                pid_t pid = fork();
                if (pid < 0) {
                    perror("fork");
                    for (int j = 0; j < n-1; j++) {
                        close(pipes[j][0]);
                        close(pipes[j][1]);
                    }
                    return -1;
                }

                if (pid == 0) {
                    /* stdin */
                    if (i > 0) {
                        if (dup2(pipes[i-1][0], STDIN_FILENO) < 0) {
                            perror("dup2 stdin");
                            _exit(0xFF);
                        }
                    }

                    /* stdout */
                    if (i < n-1) {
                        if (dup2(pipes[i][1], STDOUT_FILENO) < 0) {
                            perror("dup2 stdout");
                            _exit(0xFF);
                        }
                    } else if (fd_out >= 0) {
                        if (dup2(fd_out, STDOUT_FILENO) < 0) {
                            perror("dup2 fd_out");
                            _exit(0xFF);
                        }
                    }

                    /* stderr */
                    if (fd_err >= 0) {
                        if (dup2(fd_err, STDERR_FILENO) < 0) {
                            perror("dup2 fd_err");
                            _exit(0xFF);
                        }
                    }

                    /* fermer pipes */
                    for (int j = 0; j < n-1; j++) {
                        close(pipes[j][0]);
                        close(pipes[j][1]);
                    }

                    /* important: fermer fd_out/fd_err dans le fils si ouverts */
                    if (fd_out >= 0) close(fd_out);
                    if (fd_err >= 0) close(fd_err);

                    /* exécuter la sous-commande (simple seulement) */
                    if (cmd->cmds[i].type != TYPE_SIMPLE) {
                        fprintf(stderr, "Pipeline : sous-commande non simple\n");
                        _exit(0xFF);
                    }

                    exec_simple_no_fork(&cmd->cmds[i]);
                    _exit(127);
                }

                pids[i] = pid;
            }

            /* père: fermer les pipes */
            for (int i = 0; i < n-1; i++) {
                close(pipes[i][0]);
                close(pipes[i][1]);
            }

            /* attendre tous les fils, et récupérer le code du dernier */
            int last_status = 0xFFFF;
            for (int i = 0; i < n; i++) {
                int status;
                if (waitpid(pids[i], &status, 0) < 0) {
                    perror("waitpid");
                }
                if (pids[i] == pids[n-1]) {
                    if (WIFEXITED(status)) last_status = (uint16_t)WEXITSTATUS(status);
                    else last_status = 0xFFFF;
                }
            }

            return last_status;
        }

        case TYPE_IF : {
            // on attend 2 ou 3 sous-commandes : cond, then, [else]
            if ((cmd->nb_cmds != 2) && (cmd->nb_cmds != 3)) {
                fprintf(stderr, "IF doit avoir 2 ou 3 sous-commandes\n");
                errno = EINVAL;
                return -1;
            }

            int cond_ret = run_complex_with_fds(&cmd->cmds[0], fd_out, fd_err);
            if (cond_ret < 0) return -1;

            if (cond_ret == 0) {
                // then
                int then_ret = run_complex_with_fds(&cmd->cmds[1], fd_out, fd_err);
                return then_ret;
            } else {
                // else optionnel
                if (cmd->nb_cmds == 3) {
                    int else_ret = run_complex_with_fds(&cmd->cmds[2], fd_out, fd_err);
                    return else_ret;
                } else {
                    // pas de else : on renvoie le status de la condition
                    return cond_ret;
                }
            }
        }

        default:
            fprintf(stderr, "run_complex_with_fds : type inconnu 0x%04x\n", cmd->type);
            errno = EINVAL;
            return -1;
    }
}

/**
 * Exécute une commande composite (séquence, etc.).
 *
 * Pour TYPE_SEQUENCE :
 *  - exécute toutes les sous-commandes, même si certaines échouent
 *  - retourne le code de retour de la dernière sous-commande exécutée
 *
 */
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

    int ret = run_complex_with_fds(cmd, fd_out, fd_err);

    if (fd_out >= 0) close(fd_out);
    if (fd_err >= 0) close(fd_err);

    return ret;
}
static void exec_simple_no_fork(const command *cmd)
{
    if (!cmd || cmd->type != TYPE_SIMPLE) {
        _exit(0xFF);
    }

    const arguments *args = &cmd->args;
    if (args->argc == 0 || !args->argv || !args->argv[0] || !args->argv[0]->data) {
        _exit(0xFF);
    }

    char **argv = calloc(args->argc + 1, sizeof(char *));
    if (!argv) _exit(0xFF);

    for (uint32_t i = 0; i < args->argc; i++) {
        argv[i] = (args->argv[i] && args->argv[i]->data) ? (char*)args->argv[i]->data : NULL;
    }
    argv[args->argc] = NULL;

    execvp(argv[0], argv);

    /* si on est là -> exec a échoué */
    perror("execvp");
    _exit(127);
}


