/**
 * Arguments.c
 *
 * Ce module gère la lecture, la libération et l'affichage des arguments
 * de commande, au format sérialisé défini dans le sujet.
 *
 * Structure arguments :
 *   - uint32_t argc   : nombre d'arguments,
 *   - String **argv   : tableau dynamique de `argc` pointeurs vers String.
 *
 * Format sérialisé (type `arguments` dans l'énoncé) :
 *   - ARGC <uint32> en big-endian,
 *   - ARGV[0..ARGC-1] : chaque élément est un `String` sérialisé
 *     (longueur + données).
 *
 * Fonctions :
 *   - make_arguments_fd(fd, &a)    : lit ARGC + ARGV[...] depuis un descripteur,
 *   - make_arguments_path(path,&a) : lit depuis un fichier à partir de son chemin,
 *   - arguments_free(&a)           : libère le tableau argv alloué,
 *   - print_arguments(&a)          : affiche argc et chaque argument.
 *
 * Notes :
 *   - Les entiers ARGC sont stockés en big-endian et convertis via be32toh().
 *   - Les chaînes sont lues via deserialize_string(fd) (définie dans String.c).
 *   - La mémoire pour argv est allouée avec malloc() et doit être libérée
 *     avec arguments_free().
 *
 * Auteur : NANTHAGOPALAN Thanus
 */

#include "Arguments.h"
#include <unistd.h>
#include <endian.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>  
#include <fcntl.h>

/**
 * Lecture d'une structure arguments depuis un descripteur de fichier.
 *
 * Initialise a->argc et a->argv, lit ARGC en big-endian, puis alloue
 * et remplit le tableau argv avec argc chaînes sérialisées.
 */
int make_arguments_fd(int fd, arguments *a) {
    if (a == NULL) {
        perror ("argument NULL");
        return -1;
    }
    a->argc = 0;
    a->argv = NULL;
    uint32_t be_argc;
    int rd = read(fd, &be_argc, sizeof(be_argc));
    if(rd < 0) {
        perror("read");
        return -1;
    } else if (rd != sizeof(be_argc)) {
        return -1;
    }
    uint32_t argc = be32toh(be_argc);
    if (argc == 0) {
        return -1;
    }
    String **argv = malloc(argc * sizeof(String *));
    if (argv == NULL) {
        perror("malloc");
        return -1;
    }
    for (uint32_t i = 0; i < argc; i++) {
        argv[i] = deserialize_string(fd);
        if (argv[i] == NULL) {
            for (uint32_t j = 0; j < i; j++) {
                free_string(argv[j]);
            }
            free(argv);
            return -1;
        }
    }
    if (argv[0]->length == 0) {
        for (uint32_t i = 0; i < argc; i++) {
            free_string(argv[i]);
        }
        free(argv);
        return -1;
    }
    a->argc = argc;
    a->argv = argv;
    return 0;
}

/**
 * Lecture d'une structure arguments à partir d'un fichier.
 *
 * Ouvre le fichier en lecture, délègue à make_arguments_fd(),
 * puis ferme le descripteur.
 */
int make_arguments_path(const char *path, arguments *a) {
    if(path == NULL) {
        return -1;
    }
    int fd = open(path, O_RDONLY);
    if(fd < 0) {
        perror("open");
        return -1;
    }
    int ret = make_arguments_fd(fd, a);
    if (close(fd) < 0) {
        perror("close");
    }
    return ret;
}

/**
 * Libère le tableau argv d'une structure arguments.
 *
 * Remet argc à 0 et argv à NULL.
 */
void arguments_free(arguments *a) {
    if(a != NULL) {
        if(a->argv != NULL) {
            for (uint32_t i = 0; i < a->argc; i++) {
               if(a->argv[i] != NULL) {
                    free_string(a->argv[i]);
               }
            }
            free(a->argv);
        }
        a->argc = 0;
        a->argv = NULL; 
    }
}


/**
 * Affiche le contenu d'une structure arguments pour le débogage.
 *
 * Affiche le nombre d'arguments puis chaque argv[i] en tant que chaîne C.
 */
void print_arguments(const arguments *a) {
    if (a != NULL) {
        printf("argc : %u\n", a->argc);
        for (uint32_t i = 0; i < a->argc; i++) {
            if((a->argv[i] != NULL) && (a->argv[i])->data) {
                printf("argv[%i] : %s\n", i, (char *) (a->argv[i])->data);
            }
        }
    }
}
/**
 * Sérialise une structure arguments vers un descripteur de fichier.
 *
 * Écrit ARGC en big-endian, puis chaque chaîne argv[i] sérialisée.
 */
int serialize_arguments(int fd, const arguments *args) {
    if (!args) return -1;

    uint32_t be_argc = htobe32(args->argc);

    if (write(fd, &be_argc, 4) != 4)
        return -1;

    for (uint32_t i = 0; i < args->argc; i++) {
        if (serialize_string(fd, args->argv[i]) < 0)
            return -1;
    }

    return 0;
}