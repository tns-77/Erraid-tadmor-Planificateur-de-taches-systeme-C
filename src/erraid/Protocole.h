#ifndef PROTOCOLE_H
#define PROTOCOLE_H

#include <stdint.h>
#include "../Serialisation/Command.h" // pour la commande de la tâche
#include "../Serialisation/Timing.h"  // pour le timing

/*
 * Protocole de communication entre le client (tadmor) et le démon (erraid)
 *
 * Les requêtes du client sont identifiées par un OPCODE.
 * Les réponses du démon sont identifiées par un ANSTYPE.
 * Les structures ci-dessous correspondent uniquement aux requêtes et réponses
 * nécessaires pour le jalon 2.
 */

/* OPCODES pour les requêtes */
#define OPCODE_LIST   0x4C53 // 'LS' : lister toutes les tâches
#define OPCODE_TIMES  0x5458 // 'TX' : historique des exécutions d'une tâche
#define OPCODE_STDOUT 0x534F // 'SO' : dernier stdout d'une tâche
#define OPCODE_STDERR 0x5345 // 'SE' : dernier stderr d'une tâche

/* ANSTYPES pour les réponses */
#define ANSTYPE_OK 0x4F4B // 'OK' : succès
#define ANSTYPE_ER 0x4552 // 'ER' : erreur

/* Codes d'erreur possibles */
#define ERRCODE_NF 0x4E46 // 'NF' : tâche non trouvée
#define ERRCODE_NR 0x4E52 // 'NR' : tâche non encore exécutée

/* Structure représentant une requête du client */
typedef struct {
    uint16_t opcode;   // OPCODE_LIST / OPCODE_TIMES / OPCODE_STDOUT / OPCODE_STDERR
    uint64_t taskid;   // identifiant de la tâche (0 si non applicable, ex : LIST)
} request;

/* Structure représentant un run d'une tâche */
typedef struct {
    int64_t time;       // timestamp de l'exécution (secondes depuis 1970-01-01)
    uint16_t exitcode;  // code de retour (ou 0xFFFF si pas applicable)
} task_run_wrapper;

/* Structure représentant une réponse du démon */
typedef struct {
    uint16_t anstype;  // ANSTYPE_OK ou ANSTYPE_ER
    union {
        /* Si anstype == OK */
        struct {
            uint32_t nb_tasks;       // nombre de tâches pour LIST
            struct {
                uint64_t taskid;     // identifiant de la tâche
                timing *timing;      // timing de la tâche
                command *cmd;        // commande associée
            } *tasks;                // tableau de tâches
            uint32_t nb_runs;        // nombre de runs pour TIMES_EXITCODES
            task_run_wrapper *runs;  // tableau des runs
            char *output;            // contenu stdout ou stderr pour SO/SE
        } ok_data;

        /* Si anstype == ER */
        struct {
            uint16_t errcode;        // code d'erreur (NF, NR, etc.)
        } err_data;
    };
} reply;

#endif
