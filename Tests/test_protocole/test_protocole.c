/**
 * test_protocole_simple2.c
 *
 * Test minimal des fonctions free_request et free_reply
 * pour le deuxième jalon (taskid, runs, output), sans timing ni cmd.
 *
 * L'objectif est de vérifier que la libération fonctionne
 * correctement sur les champs réellement utilisés pour le 2e jalon.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "../../src/erraid/Protocole.h"

int main() {
    printf("=== TEST DE PROTOCOLE SIMPLE (2ème jalon) ===\n");

    // --- Test request ---
    request *req = calloc(1, sizeof(request));
    if (!req) { perror("calloc request"); exit(1); }
    req->opcode = OPCODE_LIST;
    req->taskid = 123;  // identifiant de tâche pour le test
    req->timing = NULL; // pas utilisé
    req->cmd = NULL;    // pas utilisé
    req->task_ids = NULL;
    req->nb_tasks = 0;

    printf("[DEBUG] Request créée : opcode=0x%X, taskid=%lu, timing=NULL, cmd=NULL\n",
           req->opcode, req->taskid);

    printf("[INFO] Libération de la request...\n");
    free_request(req);
    printf("[INFO] Request libérée !\n");

    // --- Test reply ---
    reply *rep = calloc(1, sizeof(reply));
    if (!rep) { perror("calloc reply"); exit(1); }
    rep->anstype = ANSTYPE_OK;

    // On simule une tâche avec taskid uniquement, cmd et timing à NULL
    rep->ok_data.nb_tasks = 1;
    rep->ok_data.tasks = calloc(1, sizeof(*rep->ok_data.tasks));
    rep->ok_data.tasks[0].taskid = 456;
    rep->ok_data.tasks[0].cmd = NULL;
    rep->ok_data.tasks[0].timing = NULL;

    // Tableau de runs pour OPCODE_TIMES
    rep->ok_data.nb_runs = 2;
    rep->ok_data.runs = calloc(2, sizeof(task_run_wrapper));
    rep->ok_data.runs[0].time = 1000;
    rep->ok_data.runs[0].exitcode = 0;
    rep->ok_data.runs[1].time = 2000;
    rep->ok_data.runs[1].exitcode = 1;

     // Contenu stdout/stderr avec make_string
    rep->ok_data.output = *make_string("Contenu test"); 

    

    printf("[DEBUG] Reply créée : anstype=0x%X, taskid[0]=%lu, nb_runs=%u, output=%s\n",
           rep->anstype, rep->ok_data.tasks[0].taskid,
           rep->ok_data.nb_runs, rep->ok_data.output.data);

    printf("[INFO] Libération de la reply...\n");
    free_reply(rep);
    printf("[INFO] Reply libérée !\n");

    printf("=== TEST TERMINÉ ===\n");
    return 0;
}
