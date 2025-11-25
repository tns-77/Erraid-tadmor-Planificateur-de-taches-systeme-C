#ifndef EXEC_COMMAND_H
#define EXEC_COMMAND_H

#include "../Serialisation/Command.h"

/**
 * Exécute une commande simple (TYPE_SIMPLE) avec redirection éventuelle
 * de stdout/stderr vers des fichiers.
 *
 * Retourne :
 *  - le code de retour du processus fils si tout se passe bien
 *  - -1 en cas d’erreur (cmd NULL, pas simple, fork/exec/wait fail…)
 */
int run_command_if_simple(const command *cmd,
                          const char *stdout_path,
                          const char *stderr_path);

/**
 * Exécute une commande composite (séquence, etc.).
 *
 * Pour TYPE_SEQUENCE :
 *  - exécute toutes les sous-commandes, même si certaines échouent
 *  - retourne le code de retour de la dernière sous-commande exécutée
 *
 * Pour TYPE_PIPELINE / TYPE_IF :
 *  - actuellement non implémenté → retourne -1 et met errno = ENOSYS
 */
int run_command_if_complexe(const command *cmd,
                            const char *stdout_path,
                            const char *stderr_path);

#endif