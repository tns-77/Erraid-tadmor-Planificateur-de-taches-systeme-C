/**
 * Timing.c
 *
 * Ce module gère la lecture, l’écriture et l’affichage des timings,
 * qui représentent les horaires d’exécution d’une tâche .
 * 
 * Structure timing :
 *   - uint64_t minutes    : 60 bits pour les minutes (0-59)
 *   - uint32_t hours      : 24 bits pour les heures (0-23)
 *   - uint8_t  daysOfWeek : 7 bits pour les jours de la semaine (0=dim, 6=sam)
 *
 * Fonctions :
 *   - read_timing(fd, &t)      : lit 13 octets depuis fd et remplit t
 *   - write_timing(fd, &t)     : écrit 13 octets dans fd à partir de t
 *   - print_timing(&t)         : affiche le timing brut (hexadécimal)
 *   - print_timing_human(&t)   : affiche le timing de manière lisible
 *   - make_timing_from_lists(...) : génère un timing à partir de listes de minutes, heures, jours actifs
 *
 * Notes :
 *   - Les timings sont stockés en big-endian grâce aux fonctions de integers.c
 *   - print_timing_human parcourt chaque bit et affiche les indices actifs
 * 
 * Auteur : TALBI Anis
 */
#include "Timing.h"
#include "integers.h"
#include <stdio.h>
#include <unistd.h>

/**
 * Lecture d’un timing depuis un fichier (13 octets au total).
 */
int read_timing(int fd, timing *t) {
    if (!t) return -1;
    t->minutes = read_uint64(fd);
    t->hours = read_uint32(fd);
    t->daysOfWeek = read_uint8(fd);
    return 0;
}

/**
 * Écriture d’un timing dans un fichier (13 octets).
 */
int write_timing(int fd, const timing *t) {
    if (!t) return -1;
    write_uint64(fd, t->minutes);
    write_uint32(fd, t->hours);
    write_uint8(fd, t->daysOfWeek);
    return 0;
}

/**
 * Affiche le timing brut (en hexadécimal).
 */
void print_timing(const timing *t) {
    printf("MINUTES:     0x%016lX\n", t->minutes);
    printf("HOURS:       0x%08X\n", t->hours);
    printf("DAYSOFWEEK:  0x%02X\n", t->daysOfWeek);
}

/**
 * Affiche le timing sous forme lisible 
 */
void print_timing_human(const timing *t) {
    printf("Minutes: ");
    for (int i = 0; i < 60; i++)
        if ((t->minutes >> i) & 1ULL) printf("%d,", i);
    printf("\nHeures: ");
    for (int i = 0; i < 24; i++)
        if ((t->hours >> i) & 1U) printf("%d,", i);
    printf("\nJours: ");
    for (int i = 0; i < 7; i++)
        if ((t->daysOfWeek >> i) & 1U) printf("%d,", i);
    printf("\n");
}

/**
 * Génère un timing depuis des listes d’indices actifs.
 */
timing make_timing_from_lists(const int *minutes, int nb_min,
                                const int *hours, int nb_hours,
                                const int *days, int nb_days) {
    timing t = {0};
    for (int i = 0; i < nb_min; i++)
        t.minutes |= (1ULL << minutes[i]);
    for (int i = 0; i < nb_hours; i++)
        t.hours |= (1U << hours[i]);
    for (int i = 0; i < nb_days; i++)
        t.daysOfWeek |= (1U << days[i]);
    return t;
}
/** */
/**
 * Réinitialise un timing.
 */
void timing_reset(timing *t) {
    if(t) {
        t->minutes = 0;
        t->hours = 0;
        t->daysOfWeek = 0;
    }
}
