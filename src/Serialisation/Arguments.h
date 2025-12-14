#ifndef ARGUMENTS_H
#define ARGUMENTS_H

#include "String.h"
#include <stdint.h>

/**
 * Structure représentant une liste d'arguments de commande.
 *
 * Correspond au type `arguments` décrit dans l'énoncé :
 *  - ARGC <uint32> : nombre d'arguments,
 *  - ARGV[0..ARGC-1] : tableau de chaînes `String`.
 *
 * Remarque :
 *  - argv est un tableau alloué dynamiquement de `argc` éléments.
 */
typedef struct {
    uint32_t argc;
    String **argv;
} arguments;

/**
 * Lecture d'arguments depuis un descripteur de fichier (format binaire sérialisé).
 *
 * Format attendu dans le fichier :
 *  - ARGC <uint32> en big-endian,
 *  - puis ARGC chaînes au format `String` sérialisé.
 */
int make_arguments_fd(int fd, arguments *a);

/**
 * Lecture d'arguments à partir d'un chemin de fichier.
 *
 * Ouvre le fichier en lecture, appelle make_arguments_fd(),
 * puis ferme le fichier.
 */
int make_arguments_path(const char *path, arguments *a);

/**
 * Sérialise des arguments selon le protocole :
 *   ARGC <uint32 BE>
 *   ARGV[i] <string>
 */
int serialize_arguments(int fd, const arguments *args);

/**
 * Libération de la mémoire associée à une structure arguments.
 *
 * Libère le tableau argv et remet argc à 0.
 * Ne libère pas la structure pointée par `a` elle-même.
 */
void arguments_free(arguments *a);

/**
 * Affichage du contenu d'une structure arguments.
 *
 * Affiche argc puis chaque argument argv[i] sous forme de chaîne C.
 * Principalement utilisé pour le débogage et les tests.
 */
void print_arguments(const arguments *a);
#endif