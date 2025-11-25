#ifndef TIMING_H
#define TIMING_H

#include <stdint.h>

/**
 * Structure représentant un timing .
 */
typedef struct {
    uint64_t minutes;     // 60 bits utiles
    uint32_t hours;       // 24 bits utiles
    uint8_t  daysOfWeek;  // 7 bits utiles
} timing;

/**
 * Lecture/écriture d’un timing depuis/vers un flux binaire (en big-endian).
 */
int read_timing(int fd, timing *t);
int write_timing(int fd, const timing *t);

/**
 * Fonctions utilitaires : affichage et génération.
 */
void print_timing(const timing *t);
void print_timing_human(const timing *t);

/**
 * Génère un timing à partir de listes de minutes/heures/jours 
 */
timing make_timing_from_lists(const int *minutes, int nb_min,
                                const int *hours, int nb_hours,
                                const int *days, int nb_days);


void timing_reset(timing *t);

#endif