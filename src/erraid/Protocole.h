#ifndef PROTOCOLE_H
#define PROTOCOLE_H

#include <stdint.h>
#include "../Serialisation/Command.h" // pour la commande de la tâche
#include "../Serialisation/Timing.h"  // pour le timing
#include "../Serialisation/String.h"  // pour le contenu stdout/stderr

/*
 * Protocole de communication entre le client (tadmor) et le démon (erraid)
 *
 * Les requêtes du client sont identifiées par un OPCODE.
 * Les réponses du démon sont identifiées par un ANSTYPE.
 */

/* OPCODES pour les requêtes */
#define OPCODE_LIST   0x4C53 // 'LS' : lister toutes les tâches
#define OPCODE_TIMES  0x5458 // 'TX' : historique des exécutions d'une tâche
#define OPCODE_STDOUT 0x534F // 'SO' : dernier stdout d'une tâche
#define OPCODE_STDERR 0x5345 // 'SE' : dernier stderr d'une tâche
#define OPCODE_CREATE 0x4352 // 'CR' : créer une tâche simple
#define OPCODE_COMBINE 0x4342 // 'CB'  : combiner plusieurs tâches
#define OPCODE_REMOVE  0x524D // 'RM'  : supprimer une tâche
#define OPCODE_TERMINATE 0x4B49 // 'TM' : arrêter le démon



/* ANSTYPES pour les réponses */
#define ANSTYPE_OK 0x4F4B // 'OK' : succès
#define ANSTYPE_ER 0x4552 // 'ER' : erreur

/* Codes d'erreur possibles */
#define ERRCODE_NF 0x4E46 // 'NF' : tâche non trouvée
#define ERRCODE_NR 0x4E52 // 'NR' : tâche non encore exécutée

/* Structure représentant une requête du client */
typedef struct {
    uint16_t opcode;   // OPCODE_LIST / OPCODE_TIMES / OPCODE_STDOUT / OPCODE_STDERR pour le 2ème Jalon 
    uint64_t taskid;   // identifiant de la tâche (0 si non applicable, ex : LIST)
    timing *timing;      // pour CREATE / COMBINE
    command *cmd;        // pour CREATE
    uint16_t combine_type; // pour COMBINE
    uint32_t nb_tasks;     // pour COMBINE
    uint64_t *task_ids;    // tableau pour COMBINE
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
            String output;            // contenu stdout ou stderr pour SO/SE
        } ok_data;

        /* Si anstype == ER */
        struct {
            uint16_t errcode;        // code d'erreur (NF, NR, etc.)
        } err_data;
    };
} reply;

/**
 * free_request - Libère dynamiquement une requête
 *
 * Cette fonction libère tous les champs alloués dynamiquement dans
 * la structure request, à savoir :
 *   - timing
 *   - cmd
 *   - task_ids
 *
 * Puis libère la structure request elle-même.
 */
void free_request(request *req) {
    if (!req) return;

    if (req->timing) {
        free(req->timing);
        req->timing = NULL;
    }

    if (req->cmd) {
        command_free(req->cmd);
        req->cmd = NULL;
    }

    if (req->task_ids) {
        free(req->task_ids);
        req->task_ids = NULL;
    }

    free(req);
}

/**
 * free_reply - Libère dynamiquement une réponse
 *
 * Cette fonction libère tous les champs alloués dynamiquement dans
 * la structure reply si nécessaire :
 *   - ok_data.tasks (avec cmd et timing de chaque tâche)
 *   - ok_data.runs
 *   - ok_data.output
 *
 * Puis libère la structure reply elle-même.
 */
void free_reply(reply *rep) {
    if (!rep) return;

    if (rep->anstype == ANSTYPE_OK) {
        /* Libération du tableau de tâches et de leurs champs */
        if (rep->ok_data.tasks) {
            for (uint32_t i = 0; i < rep->ok_data.nb_tasks; i++) {
                if (rep->ok_data.tasks[i].cmd) {
                    command_free(rep->ok_data.tasks[i].cmd);
                    rep->ok_data.tasks[i].cmd = NULL;
                }
                if (rep->ok_data.tasks[i].timing) {
                    free(rep->ok_data.tasks[i].timing);
                    rep->ok_data.tasks[i].timing = NULL;
                }
            }
            free(rep->ok_data.tasks);
            rep->ok_data.tasks = NULL;
        }

        /* Libération du tableau de runs */
        if (rep->ok_data.runs) {
            free(rep->ok_data.runs);
            rep->ok_data.runs = NULL;
        }

        /* Libération du contenu stdout/stderr , je n'utilise pas free_string car dans mes structures j'ai un String et non un String* , jene veux pas m'embêter avec un pointeur pour rien */
        rep->ok_data.output.length = 0;
        rep->ok_data.output.data = NULL;

    }

    free(rep);
}


#endif
