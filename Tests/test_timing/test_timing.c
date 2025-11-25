/**
 * test_timing.c
 *
 * Ce programme parcourt un répertoire contenant des fichiers `timing` récupérés de l'arborence donnée  et 
 * teste l’implémentation de lecture et d’affichage des timings.
 *
 * Fonctionnalités :
 *   - display_timing_file(path, task_name) :
 *       Lit un fichier timing depuis `path` et affiche :
 *         - Hex dump des champs minutes, hours et daysOfWeek
 *         - Lecture humaine des indices actifs (minutes, heures, jours)
 *   - test_all_timings(tasks_dir) :
 *       Parcourt tous les fichiers du dossier `tasks_dir` et appelle display_timing_file sur chacun
 *   - main(argc, argv) :
 *       Prend en argument le chemin du dossier contenant les fichiers timing
 *       et lance les tests.
 *
 *
 * Objectif :
 *   Vérifier que les fonctions read_timing et print_timing_human fonctionnent
 *   correctement sur les fichiers de timing fournis (exemples d’arborescence de la prof).
 */
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <string.h>
#include "../../src/Serialisation/Timing.h"
#include "../../src/Serialisation/integers.h"

// Fonction qui lit un fichier timing et affiche son contenu
void display_timing_file(const char *path, const char *task_name) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror("fopen");
        return;
    }

    timing t;
    if (read_timing(fileno(f), &t) != 0) {
        printf("Erreur lecture timing: %s\n", path);
        fclose(f);
        return;
    }
    fclose(f);

    // Affichage hexadécimal
    printf("==== Tâche : %s ====\n", task_name);
    printf("Hex dump des champs :\n");
    printf("Minutes     : 0x%016lX\n", t.minutes);
    printf("Hours       : 0x%08X\n", t.hours);
    printf("DaysOfWeek  : 0x%02X\n", t.daysOfWeek);

    // Affichage humain
    printf("\nLecture humaine :\n");
    print_timing_human(&t);

    printf("\n-----------------------------------------\n\n");
}

// Parcourt un dossier et affiche tous les fichiers timing
void test_all_timings(const char *tasks_dir) {
    DIR *dir = opendir(tasks_dir);
    if (!dir) {
        perror("opendir");
        return;
    }

    struct dirent *entry;
    char path[512];

    while ((entry = readdir(dir)) != NULL) {
        // Ignorer . et ..
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        snprintf(path, sizeof(path), "%s/%s", tasks_dir, entry->d_name);

        FILE *f = fopen(path, "rb");
        if (f) {
            fclose(f);
            display_timing_file(path, entry->d_name);
        } else {
            printf("Impossible d'ouvrir %s\n", entry->d_name);
        }
    }

    closedir(dir);
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        printf("Usage: %s <tasks_directory>\n", argv[0]);
        return 1;
    }

    const char *tasks_dir = argv[1];
    test_all_timings(tasks_dir);

    return 0;
}
