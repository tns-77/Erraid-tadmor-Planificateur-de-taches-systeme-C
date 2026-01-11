#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <stdint.h>
#include <linux/limits.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include "../erraid/Protocole.h"
#include "../Serialisation/Timing.h"
#include "../Serialisation/Command.h"
#include "../Serialisation/String.h"
#include "../Serialisation/integers.h"
#include "../erraid/Task.h"
#include <getopt.h>
#include <inttypes.h>
#include <ctype.h>


/* Affiche l’aide à l’utilisation à l'utilisateur lorsce qu'il se trompe 
* prog : nom du programme   
*/
static void usage(const char *prog) {
    fprintf(stderr,
        "Usage:\n  %s [-P PIPES_DIR] -l\n  %s [-P PIPES_DIR] -x TASKID\n  %s [-P PIPES_DIR] -o TASKID\n  %s [-P PIPES_DIR] -e TASKID\n %s [-P PIPES_DIR] -r TASKID\n %s [-P PIPES_DIR] -q\n %s [-P PIPES_DIR] [-n | -m MIN -H HOUR -d DAY] -c CMD [ARGS...]\n %s [-P PIPES_DIR] [-n | -m MIN -H HOUR -d DAY] (-s|-p|-i) ID1 ID2 [ID3...]\n",
        prog, prog, prog, prog, prog, prog, prog, prog);
}


/* Affiche une réponse d’erreur selon le code lu dans la reply 
* rep : pointeur vers la structure reply    
*/
static void print_error_reply(const reply *rep) {
    if (!rep) return;

    if (rep->err_data.errcode == ERRCODE_NF) {
        fprintf(stderr, "NF\n");
    } else if (rep->err_data.errcode == ERRCODE_NR) {
        fprintf(stderr, "NR\n");
    } else {
        fprintf(stderr, "ER\n");
    }
}

/* Affiche le contenu d’une chaîne de caractères de la structure String défini au Jalon 1 
(ecriture brutale des octets dans stdout)
* s : pointeur vers la structure String à afficher
*/
static void print_output_string(const String *s) {
    if (!s || s->length == 0 || s->data == NULL) {
        return;
    }
    fwrite(s->data, 1, s->length, stdout);
}

/**
 * Convertit un ensemble de bits en une chaîne de caractères lisible
 * représentant soit des valeurs isolées, soit des intervalles continus.
 *
 * Exemple :
 *  - bits actifs : {1,2,3,6,7,9}
 *  - résultat    : "1-3,6-7,9"
 *  - bits actifs : {}
 *
 * Elle est utilisée pour afficher de manière compréhensible des horaires
 * stockés sous forme compacte (bitsets), par exemple dans un planificateur
 * de tâches.
 *
 * @param max    Nombre total de bits à parcourir (ex : 60 pour les minutes)
 * @param is_set Fonction qui indique si le bit d’indice i est actif
 * @param ctx    Contexte opaque passé à is_set (bitset réel)
 *
 * @return Une chaîne allouée dynamiquement contenant la liste ou les intervalles,
 *         ou "-" si aucun bit n’est actif. La chaîne doit être libérée avec free().
 */
static char *ranges_from_bits(int max, int (*is_set)(int i, void *ctx), void *ctx) {
    // buffer large : suffisant pour minutes (0-59)
    char buf[256];
    buf[0] = '\0';
    int first_out = 1;

    int i = 0;
    while (i < max) {
        if (!is_set(i, ctx)) { i++; continue; }

        int start = i;
        int end = i;
        while (end + 1 < max && is_set(end + 1, ctx)) end++;

        char tmp[32];
        if (start == end) {
            snprintf(tmp, sizeof(tmp), "%s%d", first_out ? "" : ",", start);
        } else {
            snprintf(tmp, sizeof(tmp), "%s%d-%d", first_out ? "" : ",", start, end);
        }
        strncat(buf, tmp, sizeof(buf) - strlen(buf) - 1);
        first_out = 0;

        i = end + 1;
    }

    if (buf[0] == '\0') return strdup("-"); // aucun bit
    return strdup(buf);
}

/**
 * Teste si un bit donné est positionné dans un bitset de 60 bits
 * représentant les minutes (0 à 59).
 *
 * Cette fonction est utilisée comme callback par ranges_from_bits
 * afin de vérifier si une minute donnée est sélectionnée.
 *
 * @param i   Indice du bit à tester (minute)
 * @param ctx Pointeur vers un uint64_t contenant le bitset des minutes
 *
 * @return 1 si la minute est active, 0 sinon
 */

static int is_set_60(int i, void *ctx) {
    uint64_t bits = *(uint64_t *)ctx;
    return ((bits >> i) & 1ULL) != 0;
}

/**
 * Convertit un bitset représentant les minutes (0 à 59) en une chaîne
 * de caractères lisible pour l’utilisateur.
 *
 * Cas particuliers :
 *  - aucun bit actif  → "-"
 *  - tous les bits actifs → "*"
 *
 * Sinon, la fonction produit une liste de valeurs ou d’intervalles
 * (ex : "10-15,30,45").
 *
 * Cette fonction sert à afficher les minutes d’exécution d’une tâche
 * dans une interface en ligne de commande.
 *
 * @param bits Bitset des minutes stocké dans un uint64_t
 *
 * @return Chaîne allouée dynamiquement représentant les minutes sélectionnées.
 *         Doit être libérée avec free().
 */

static char *bitset_to_list_60(uint64_t bits) {
    uint64_t mask = (1ULL << 60) - 1;
    bits &= mask;
    if (bits == 0) return strdup("-");
    if (bits == mask) return strdup("*");
    return ranges_from_bits(60, is_set_60, &bits);
}

/**
 * Teste si un bit donné est positionné dans un bitset de 24 bits
 * représentant les heures (0 à 23).
 *
 * Cette fonction est utilisée comme callback par ranges_from_bits
 * pour vérifier si une heure donnée est sélectionnée.
 *
 * @param i   Indice du bit à tester (heure)
 * @param ctx Pointeur vers un uint32_t contenant le bitset des heures
 *
 * @return 1 si l’heure est active, 0 sinon
 */
static int is_set_24(int i, void *ctx) {
    uint32_t bits = *(uint32_t *)ctx;
    return ((bits >> i) & 1U) != 0;
}

/**
 * Convertit un bitset représentant les heures (0 à 23) en une chaîne
 * de caractères lisible.
 *
 * Cas particuliers :
 *  - aucun bit actif  → "-"
 *  - toutes les heures actives → "*"
 *
 * Sinon, la fonction génère une liste ou des intervalles d’heures
 * (ex : "8-12,14,18").
 *
 * Cette fonction est utilisée pour afficher les heures d’exécution
 * d’une tâche planifiée.
 *
 * @param bits Bitset des heures stocké dans un uint32_t
 *
 * @return Chaîne allouée dynamiquement représentant les heures sélectionnées.
 *         Doit être libérée avec free().
 */
static char *bitset_to_list_24(uint32_t bits) {
    uint32_t mask = (1U << 24) - 1;
    bits &= mask;
    if (bits == 0) return strdup("-");
    if (bits == mask) return strdup("*");
    return ranges_from_bits(24, is_set_24, &bits);
}

/**
 * Teste si un bit donné est positionné dans un bitset de 7 bits
 * représentant les jours de la semaine.
 *
 * Convention utilisée :
 *  - 0 : dimanche
 *  - 1 : lundi
 *  - 2 : mardi
 *  - 3 : mercredi
 *  - 4 : jeudi
 *  - 5 : vendredi
 *  - 6 : samedi
 *
 * @param i   Indice du bit à tester (jour de la semaine)
 * @param ctx Pointeur vers un uint8_t contenant le bitset des jours
 *
 * @return 1 si le jour est actif, 0 sinon
 */
static int is_set_7(int i, void *ctx) {
    uint8_t bits = *(uint8_t *)ctx;
    return ((bits >> i) & 1U) != 0;
}

/**
 * Convertit un bitset représentant les jours de la semaine (0 à 6)
 * en une chaîne de caractères lisible.
 *
 * Cas particuliers :
 *  - aucun jour sélectionné → "-"
 *  - tous les jours sélectionnés → "*"
 *
 * Sinon, la fonction produit une liste ou des intervalles
 * (ex : "1-5" pour lundi à vendredi).
 *
 * Cette fonction est utilisée pour afficher les jours d’exécution
 * d’une tâche planifiée.
 *
 * @param bits Bitset des jours stocké dans un uint8_t
 *
 * @return Chaîne allouée dynamiquement représentant les jours sélectionnés.
 *         Doit être libérée avec free().
 */
static char *bitset_to_list_7(uint8_t bits) {
    uint8_t mask = 0x7F;
    bits &= mask;
    if (bits == 0) return strdup("-");
    if (bits == mask) return strdup("*");
    return ranges_from_bits(7, is_set_7, &bits);
}

/**
 * Convertit une structure timing interne en une représentation textuelle
 * lisible pour l’utilisateur.
 *
 * Les champs minutes, heures et jours de la semaine sont stockés sous forme
 * de bitsets pour des raisons d’efficacité. Cette fonction les transforme
 * en chaînes de caractères compréhensibles (listes ou intervalles).
 *
 * Si le pointeur timing est NULL, les trois champs sont initialisés à "-"
 * afin d’indiquer l’absence de contraintes temporelles.
 *
 * Les chaînes retournées sont allouées dynamiquement et doivent être libérées
 * par l’appelant à l’aide de free().
 *
 * @param t        Pointeur vers la structure timing à convertir
 * @param out_min  Chaîne résultat pour les minutes
 * @param out_hour Chaîne résultat pour les heures
 * @param out_day  Chaîne résultat pour les jours de la semaine
 */
static void timing_to_correct(const timing *t, char **out_min, char **out_hour, char **out_day) {
    if (!t) {
        *out_min  = strdup("-");
        *out_hour = strdup("-");
        *out_day  = strdup("-");
        return;
    }
    *out_min  = bitset_to_list_60(t->minutes);
    *out_hour = bitset_to_list_24(t->hours);
    *out_day  = bitset_to_list_7(t->daysOfWeek);
}

/**
 * sbuf (string buffer)
 *
 * Structure utilitaire représentant une chaîne de caractères dynamique.
 * Elle permet de construire progressivement une chaîne sans avoir à gérer
 * manuellement les reallocations à chaque ajout.
 *
 * - data : pointeur vers le buffer mémoire contenant la chaîne
 * - len  : longueur actuelle de la chaîne (sans le '\0')
 * - cap  : capacité totale allouée du buffer
 *
 * La chaîne est toujours maintenue terminée par '\0'.
 */
typedef struct {
    char *data;
    size_t len;
    size_t cap;
} sbuf;


/**
 * Initialise un buffer de chaîne dynamique.
 *
 * Alloue un buffer initial de taille fixe (256 octets), initialise la longueur
 * à zéro et garantit que la chaîne est valide (terminée par '\0').
 *
 * Cette fonction doit être appelée avant toute utilisation du sbuf.
 *
 * @param b Pointeur vers le sbuf à initialiser
 *
 * @return 0 en cas de succès, -1 en cas d’échec d’allocation mémoire
 */
static int sbuf_init(sbuf *b) {
    b->cap = 256;
    b->len = 0;
    b->data = malloc(b->cap);
    if (!b->data) return -1;
    b->data[0] = '\0';
    return 0;
}

/**
 * Assure que le buffer dispose d’une capacité suffisante pour ajouter
 * un certain nombre de caractères supplémentaires.
 *
 * Si la capacité actuelle est insuffisante, le buffer est réalloué avec
 * une taille doublée jusqu’à être suffisante.
 *
 * Cette stratégie permet de garantir une complexité amortie linéaire
 * lors de la construction de chaînes longues.
 *
 * @param b     Pointeur vers le sbuf
 * @param extra Nombre de caractères supplémentaires à ajouter
 *
 * @return 0 en cas de succès, -1 en cas d’échec de réallocation
 */
static int sbuf_reserve(sbuf *b, size_t extra) {
    if (b->len + extra + 1 <= b->cap) return 0;
    size_t newcap = b->cap;
    while (newcap < b->len + extra + 1) newcap *= 2;
    char *p = realloc(b->data, newcap);
    if (!p) return -1;
    b->data = p;
    b->cap = newcap;
    return 0;
}

/**
 * Ajoute une chaîne de caractères à la fin du buffer.
 *
 * La fonction s’assure que la capacité du buffer est suffisante, puis
 * copie la chaîne à la suite du contenu existant.
 *
 * La chaîne résultante est toujours terminée par '\0'.
 *
 * @param b Pointeur vers le sbuf
 * @param s Chaîne à ajouter
 *
 * @return 0 en cas de succès, -1 en cas d’erreur mémoire
 */
static int sbuf_append(sbuf *b, const char *s) {
    size_t n = strlen(s);
    if (sbuf_reserve(b, n) < 0) return -1;
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return 0;
}

/**
 * Détermine si une chaîne doit être entourée de guillemets.
 *
 * Une chaîne nécessite des guillemets si elle contient des caractères
 * d’espacement (espace, tabulation ou saut de ligne).
 *
 * Cette fonction est utilisée lors de la construction de commandes
 * afin de préserver les arguments contenant des espaces.
 *
 * @param s Chaîne à analyser
 *
 * @return 1 si des guillemets sont nécessaires, 0 sinon
 */
static int needs_quotes(const char *s) {
    for (const char *p = s; *p; p++) {
        if (*p == ' ' || *p == '\t' || *p == '\n') return 1;
    }
    return 0;
}

/**
 * Ajoute une chaîne au buffer en l’entourant de guillemets si nécessaire.
 *
 * Si la chaîne ne contient aucun caractère d’espacement, elle est ajoutée
 * telle quelle. Sinon :
 *  - elle est entourée de guillemets doubles
 *  - les guillemets internes sont échappés (\"), afin de produire
 *    une chaîne valide.
 *
 * Cette fonction est particulièrement utile pour reconstruire une ligne
 * de commande à partir d’arguments.
 *
 * @param b Pointeur vers le sbuf
 * @param s Chaîne à ajouter
 *
 * @return 0 en cas de succès, -1 en cas d’erreur mémoire
 */
static int sbuf_append_quoted(sbuf *b, const char *s) {
    if (!needs_quotes(s)) return sbuf_append(b, s);

    if (sbuf_append(b, "\"") < 0) return -1;
    for (const char *p = s; *p; p++) {
        if (*p == '"') {
            if (sbuf_append(b, "\\\"") < 0) return -1;
        } else {
            char c[2] = {*p, '\0'};
            if (sbuf_append(b, c) < 0) return -1;
        }
    }
    return sbuf_append(b, "\"");
}

/**
 * Transfère la propriété du buffer interne à l’appelant.
 *
 * Cette fonction retourne le pointeur vers la chaîne construite et
 * réinitialise le sbuf afin d’éviter toute double libération.
 *
 * Après l’appel, le sbuf ne contient plus de données valides.
 *
 * L’appelant devient responsable de libérer la mémoire retournée
 * à l’aide de free().
 *
 * @param b Pointeur vers le sbuf
 *
 * @return Pointeur vers la chaîne construite
 */
static char *sbuf_steal(sbuf *b) {
    char *p = b->data;
    b->data = NULL;
    b->len = b->cap = 0;
    return p;
}

/**
 * Indique si une commande est de type simple.
 *
 * Cette fonction vérifie :
 *  - que le pointeur vers la commande n’est pas NULL
 *  - que le type de la commande correspond à une commande simple
 *
 * Elle est utilisée pour distinguer les commandes simples des structures
 * plus complexes (pipelines, redirections, etc.).
 *
 * @param c Pointeur vers la structure command
 *
 * @return 1 si la commande est simple, 0 sinon
 */
static int is_simple_cmd(const command *c) {
    return (c != NULL) && (c->type == TYPE_SIMPLE);
}

/**
 * Construit récursivement une ligne de commande lisible à partir
 * d’une structure command.
 *
 * Cette fonction parcourt la structure hiérarchique d’une commande
 * (simple, séquence, pipeline, if/else) et ajoute les arguments
 * au buffer sbuf en respectant la syntaxe.
 *
 * Elle est utilisée pour transformer une commande interne (struct command)
 * en une chaîne qui pourrait être affichée ou exécutée dans un shell.
 *
 * Cas gérés :
 *  - TYPE_SIMPLE : arguments simples
 *  - TYPE_SEQUENCE : séquence de commandes séparées par ';'
 *  - TYPE_IF : structure conditionnelle if/then/else/fi
 *  - TYPE_PIPELINE et autres : affichage générique (<pipeline>, <complex-command>)
 *
 * @param cmd     Pointeur vers la commande à traiter
 * @param b       Pointeur vers le sbuf qui contiendra la ligne de commande
 * @param is_root Indique si c’est la commande racine (pas besoin de parenthèses)
 *
 * @return 0 en cas de succès, -1 en cas d’erreur (commande NULL ou mémoire insuffisante)
 */
static int build_cmdline_rec(const command *cmd, sbuf *b, int is_root) {
    if (!cmd) {
        return -1;
    }

    if (cmd->type == TYPE_SIMPLE) {
        for (uint32_t i = 0; i < cmd->args.argc; i++) {
            if (!cmd->args.argv || !cmd->args.argv[i] || !cmd->args.argv[i]->data) { 
                continue;
            }
            const char *arg = (const char *)cmd->args.argv[i]->data;
            if (i > 0) {
                sbuf_append(b, " ");
            }
            if (sbuf_append_quoted(b, arg) < 0) {
                return -1;
            }
        }
        return 0;
    }

    if (!is_root) sbuf_append(b, "( ");

    if ((cmd->nb_cmds == 0) || !cmd->cmds) {
        if (!is_root) sbuf_append(b, " )");
        return -1;
    }

    switch (cmd->type) {
        case TYPE_SEQUENCE: {
            for (uint32_t i = 0; i < cmd->nb_cmds; i++) {
                if (i > 0) {
                    sbuf_append(b, " ; ");
                }
                if (build_cmdline_rec(&cmd->cmds[i], b, 0) < 0) {
                    return -1;
                }
            }
            break;
        }

        case TYPE_PIPELINE:
            sbuf_append(b, "<pipeline>");
            break;

        case TYPE_IF: {
            if (cmd->nb_cmds != 2 && cmd->nb_cmds != 3) {
                return -1;
            }
            sbuf_append(b, "if ");
            if (build_cmdline_rec(&cmd->cmds[0], b, 0) < 0) {
                return -1;
            }
            if (is_simple_cmd(&cmd->cmds[0])) {
                sbuf_append(b, " ;");
            }
            sbuf_append(b, " then ");
            if (build_cmdline_rec(&cmd->cmds[1], b, 0) < 0) {
                return -1;
            }
            if (cmd->nb_cmds == 3) {
                if (is_simple_cmd(&cmd->cmds[1])) {
                    sbuf_append(b, " ;");
                }
                sbuf_append(b, " else ");
                if (build_cmdline_rec(&cmd->cmds[2], b, 0) < 0) {
                    return -1;
                }
                if (is_simple_cmd(&cmd->cmds[2])) {
                    sbuf_append(b, " ;");
                }
            } else {
                if (is_simple_cmd(&cmd->cmds[1])) {
                    sbuf_append(b, " ;");
                }
            }
            sbuf_append(b, " fi");
            break;
        }

        default:
            sbuf_append(b, "<complex-command>");
            break;
    }
    
    if (!is_root) sbuf_append(b, " )");
    return 0;
}

/**
 * Transforme une commande complète en ligne de commande lisible.
 *
 * Cette fonction initialise un sbuf, appelle la fonction récursive
 * build_cmdline_rec pour construire la ligne, puis restitue la chaîne
 * finale.
 *
 * Les chaînes sont **allouées dynamiquement** et doivent être libérées
 * par l’appelant avec free().
 *
 * @param cmd Pointeur vers la commande à convertir
 *
 * @return Chaîne de caractères représentant la commande complète,
 *         ou NULL en cas d’erreur mémoire ou si la commande est invalide
 */
static char *command_to_cmdline(const command *cmd) {
    sbuf b;
    if (sbuf_init(&b) < 0) return NULL;
    if (build_cmdline_rec(cmd, &b, 1) < 0) {
        free(b.data);
        return NULL;
    }
    return sbuf_steal(&b);
}

/**
 * Affiche la liste des exécutions d’une tâche avec leurs dates et codes de sortie.
 *
 * Cette fonction parcourt le tableau runs contenu dans la réponse (reply)
 * et affiche pour chaque exécution :
 *  - la date et l’heure au format YYYY-MM-DD HH:MM:SS
 *  - le code de sortie de la tâche
 *
 * @param rep Pointeur vers la structure reply contenant les informations d’exécution
 */
static void print_times_exitcodes(const reply *rep) {
    for (uint32_t i = 0; i < rep->ok_data.nb_runs; i++) {
        const task_run_wrapper *r = &rep->ok_data.runs[i];

        time_t tt = (time_t)r->time;
        struct tm tm;
        if (!localtime_r(&tt, &tm)) continue;

        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);

        printf("%s %u\n", buf, (unsigned)r->exitcode);
    }
}

/**
 * Affiche la liste des tâches planifiées contenues dans une reply.
 *
 * Pour chaque tâche, la fonction :
 *  - convertit les bitsets minutes, heures et jours en chaînes lisibles
 *  - convertit la commande en ligne de commande
 *  - affiche : ID : minutes heures jours commande
 *
 * @param rep Pointeur vers la reply contenant les tâches
 */
static void print_list(const reply *rep) {
    for (uint32_t i = 0; i < rep->ok_data.nb_tasks; i++) {
        const task *t = &rep->ok_data.tasks[i];

        char *min = NULL, *hour = NULL, *day = NULL;
        timing_to_correct(t->timing, &min, &hour, &day);

        char *cmdline = command_to_cmdline(t->cmd);
        if (!cmdline) cmdline = strdup("<invalid-command>");

        printf("%" PRIu64 ": %s %s %s %s\n", t->id, min, hour, day, cmdline);

        free(min);
        free(hour);
        free(day);
        free(cmdline);
    }
}

/**
 * Affiche une réponse (reply) selon le type d’opération (opcode).
 *
 * Selon l’opcode, la fonction appelle :
 *  - print_list        (OPCODE_LIST)
 *  - print_times_exitcodes (OPCODE_TIMES)
 *  - print_output_string (OPCODE_STDOUT / OPCODE_STDERR)
 *  - print OK ou erreurs pour les autres opérations
 *
 * @param opcode Code de l’opération effectuée
 * @param rep    Pointeur vers la reply à afficher
 */
static void print_reply(uint16_t opcode, const reply *rep) {
    if (!rep) return;

    if (rep->anstype == ANSTYPE_ER) {
        print_error_reply(rep);
        return;
    }

    switch (opcode) {
        case OPCODE_LIST:
            print_list(rep);
            break;

        case OPCODE_TIMES:
            print_times_exitcodes(rep);
            break;

        case OPCODE_STDOUT:
        case OPCODE_STDERR:
            print_output_string(&rep->ok_data.output);
            break;

        case OPCODE_REMOVE:
        case OPCODE_TERMINATE:
            break;

        case OPCODE_CREATE:
        case OPCODE_COMBINE:
            write_uint64(STDOUT_FILENO, rep->ok_data.tasks[0].id);
            write(STDOUT_FILENO, "\n", 1);
            break;

        default:
            write(STDOUT_FILENO, "OK\n", 3);
            break;
    }
}

/**
 * Ouvre les tubes nommés pour communiquer avec le serveur.
 *
 * Crée les chemins pour les tubes request/reply et les ouvre en lecture/écriture.
 *
 * @param pipes_dir Répertoire contenant les tubes
 * @param req       Pointeur vers le descripteur de fichier de la requête
 * @param rep       Pointeur vers le descripteur de fichier de la réponse
 *
 * @return 0 en cas de succès, -1 en cas d’erreur
 */
static int open_pipes(const char *pipes_dir, int *req, int *rep) {
    char req_path[PATH_MAX];
    char rep_path[PATH_MAX];

    snprintf(req_path, sizeof(req_path), "%s/%s", pipes_dir, "erraid-request-pipe");
    snprintf(rep_path, sizeof(rep_path), "%s/%s", pipes_dir, "erraid-reply-pipe");

    int req_fd = open(req_path, O_WRONLY);
    if (req_fd < 0) {
        perror("open request pipe");
        return -1;
    }

    int rep_fd = open(rep_path, O_RDONLY);
    if (rep_fd < 0) {
        perror("open reply pipe");
        close(req_fd);
        return -1;
    }

    *req = req_fd;
    *rep = rep_fd;

    return 0;
}

/**
 * Envoie une requête au serveur via le descripteur de requête.
 *
 * Selon l’opcode, la fonction peut également envoyer un taskid.
 *
 * @param opcode Code de l’opération à effectuer
 * @param req_fd Descripteur de fichier du pipe de requête
 * @param taskid ID de la tâche (uniquement pour certaines requêtes)
 *
 * @return 0 en cas de succès, -1 en cas d’erreur
 */
static int send_request(uint16_t opcode, int req_fd, uint64_t taskid) {
    write_uint16(req_fd, opcode);
    if (opcode == OPCODE_TIMES || opcode == OPCODE_STDOUT || opcode == OPCODE_STDERR) {
            write_uint64(req_fd, taskid);
    } else if (opcode != OPCODE_LIST) {
            fprintf(stderr, "Opcode inconnu\n");
            return -1;
    }
    return 0;
}
/**
 * send_request_full - Envoie une requête complète au démon via un descripteur
 *
 * @param opcode    : code de l'opération (OPCODE_XXX)
 * @param req_fd    : descripteur de fichier pour écrire la requête
 * @param taskid    : identifiant de la tâche (si applicable)
 * @param arguments : arguments de la tâche (pour CREATE)
 * @param timing    : structure timing associée à la tâche
 * @param nb_tasks  : nombre de tâches à combiner (pour COMBINE)
 * @param tasks     : tableau de tâches à combiner (pour COMBINE)
 *
 * Cette fonction envoie la requête correspondant à l'opcode fourni :
 *   - OPCODE_LIST, OPCODE_TIMES, OPCODE_STDOUT, OPCODE_STDERR : envoie simplement taskid si nécessaire
 *   - OPCODE_REMOVE : envoie opcode + taskid
 *   - OPCODE_TERMINATE : envoie uniquement opcode
 *   - OPCODE_CREATE : envoie opcode + timing + arguments
 *   - OPCODE_COMBINE : envoie opcode + timing + nombre de tâches + tableau de tâches
 *
 * Retour :
 *   0  : succès
 *  -1  : erreur lors de l'écriture sur req_fd
 */
static int send_request_full(uint16_t opcode , int req_fd , uint64_t taskid ,arguments *arguments ,  timing timing , uint16_t nb_tasks , task*tasks){

    if  ( opcode == (opcode == OPCODE_TIMES || opcode == OPCODE_STDOUT || opcode == OPCODE_STDERR || OPCODE_LIST ) ) {
        send_request(opcode,req_fd,taskid);
    }
    if ( opcode == OPCODE_REMOVE ) {
        write_uint16(req_fd,opcode) ; 
        write_uint64(req_fd,taskid) ;
    }
    if ( opcode == OPCODE_TERMINATE ) {
        write_uint16(req_fd,opcode) ;
    }
    if ( opcode == OPCODE_CREATE ) {
        write_uint16(req_fd,opcode) ;
        write_timing(req_fd,&timing) ;
        serialize_arguments(req_fd,arguments) ;
    }
    if ( opcode == OPCODE_COMBINE ) {
        write_uint16(req_fd,opcode) ;
        write_timing(req_fd,&timing) ;
        write_uint32(req_fd,nb_tasks) ;
        for ( uint16_t i = 0 ; i < nb_tasks ; i++ ) {
            serialize_task(req_fd,&tasks[i]);
        }
    }
}

/**
 * Lit une réponse du serveur depuis le tube rep_fd.
 *
 * Cette fonction désérialise le contenu selon l’opcode :
 *  - OPCODE_LIST : charge les tâches et leurs timings/commandes
 *  - OPCODE_TIMES : charge les exécutions de la tâche
 *  - OPCODE_STDOUT / STDERR : charge la sortie standard ou erreur
 *  - ANSTYPE_ER : lit le code d’erreur
 *  - ANSTYPE_OK : lit les données spécifiques à l’opération
 *  
 *
 * @param opcode Code de l’opération pour savoir quoi lire
 * @param rep_fd Descripteur de fichier du pipe de réponse
 *
 * @return Pointeur vers une structure reply allouée dynamiquement,
 *         ou NULL en cas d’erreur mémoire ou lecture
 */
static reply *read_reply(uint16_t opcode, int rep_fd) {
    reply *rep = calloc(1, sizeof(reply));
    if(rep == NULL) {
        perror("malloc");
        return NULL;
    }

    rep->anstype = read_uint16(rep_fd);

    if (rep->anstype == ANSTYPE_ER) {

        rep->err_data.errcode = read_uint16(rep_fd);

        if (rep->err_data.errcode == ERRCODE_NF) {
            fprintf(stderr, "tâche non trouvée\n");
        } else if (rep->err_data.errcode == ERRCODE_NR) {
            fprintf(stderr, "tâche jamais exécutée\n");
        } else {
            fprintf(stderr, "Erreur inconnue (code=0x%04x)\n", rep->err_data.errcode);
        }
        return rep;
    } else if (rep->anstype == ANSTYPE_OK) {
        switch (opcode) {

            case OPCODE_LIST: {                     // cas de la requête LIST
                uint32_t n = read_uint32(rep_fd);
                if(n > 0xFFFFFFFFu) {
                    rep->anstype = ANSTYPE_ER;
                    rep->err_data.errcode = 0xFFFF;
                    free_reply(rep);
                    return NULL;
                }
                rep->ok_data.nb_tasks = n;
                rep->ok_data.tasks = malloc(n * sizeof(task));
                if(rep->ok_data.tasks == NULL) {
                    perror("malloc");
                    rep->anstype = ANSTYPE_ER;
                    rep->err_data.errcode = 0xFFFF;
                    free_reply(rep);
                    return NULL;
                }
                for(uint64_t i = 0; i < n; i++) {
                    rep->ok_data.tasks[i].id = read_uint64(rep_fd);
                    rep->ok_data.tasks[i].timing = malloc(sizeof(timing));
                    if(rep->ok_data.tasks[i].timing == NULL) {
                        perror("malloc");
                        rep->anstype = ANSTYPE_ER;
                        rep->err_data.errcode = 0xFFFF;
                        free_reply(rep);
                        return NULL;
                    }
                    if(read_timing(rep_fd, rep->ok_data.tasks[i].timing) < 0) {
                        fprintf(stderr, "read_timing fail\n");
                        rep->anstype = ANSTYPE_ER;
                        rep->err_data.errcode = 0xFFFF;
                        free_reply(rep);
                        return NULL;
                    }
                    rep->ok_data.tasks[i].cmd = malloc(sizeof(command));
                    if(rep->ok_data.tasks[i].cmd == NULL) {
                        perror("malloc");
                        rep->anstype = ANSTYPE_ER;
                        rep->err_data.errcode = 0xFFFF;
                        free_reply(rep);
                        return NULL;
                    }
                    if (deserialize_command(rep_fd, rep->ok_data.tasks[i].cmd) < 0) {
                        fprintf(stderr, "deserialize_command fail\n");
                        rep->anstype = ANSTYPE_ER;
                        rep->err_data.errcode = 0xFFFF;
                        free_reply(rep);
                        return NULL;
                    }
                }
                break;
            } 
            
            case OPCODE_TIMES: {                    // cas de la requête TIMES  
                rep->ok_data.nb_runs = read_uint32(rep_fd);
                uint32_t n = rep->ok_data.nb_runs;
                rep->ok_data.runs = malloc(n * sizeof(task_run_wrapper));
                if(rep->ok_data.runs == NULL) {
                    perror("malloc");
                    rep->anstype = ANSTYPE_ER;
                    rep->err_data.errcode = 0xFFFF;
                    free_reply(rep);
                    return NULL;
                }
                for(uint32_t i = 0; i < n; i++) {
                    rep->ok_data.runs[i].time = read_uint64(rep_fd);
                    rep->ok_data.runs[i].exitcode = read_uint16(rep_fd);
                }
                break;
            }
                
            case OPCODE_STDOUT:                    // cas de la requête STDOUT
            case OPCODE_STDERR: {                  // cas de la requête STDERR
                uint32_t length = read_uint32(rep_fd);
                rep->ok_data.output.length = length;
                rep->ok_data.output.data = NULL;
                if(length > 0) {
                    rep->ok_data.output.data = malloc(length);
                    if(rep->ok_data.output.data == NULL) {
                        perror("malloc");
                        rep->anstype = ANSTYPE_ER;
                        rep->err_data.errcode = 0xFFFF;
                        free_reply(rep);
                        return NULL;
                    }
                    uint32_t got = 0;
                    while(got < length) {
                        ssize_t r = read(rep_fd, rep->ok_data.output.data + got, length - got);
                        if(r <= 0) {
                            if(r < 0) {
                                perror("read");
                            }
                            break;
                        }
                        got += (uint32_t)r;
                    }
                    rep->ok_data.output.length = got;
                }
                break;
            }
            case OPCODE_REMOVE:               // cas de la requête REMOVE  : que ok 
            case OPCODE_TERMINATE:            // cas de la requête TERMINATE : que OK 
            case OPCODE_CREATE:                // cas de la requête CREATE
                rep->ok_data.tasks[0].id = read_uint64(rep_fd);
                if (rep->ok_data.tasks[0].id == 0 ){
                    perror("erreur lecture taskid") ;
                    free_reply(rep) ;
                    return NULL ; 

                }     
            case OPCODE_COMBINE:                // cas de la requête COMBINE
                rep->ok_data.tasks[0].id = read_uint64(rep_fd);
                if (rep->ok_data.tasks[0].id == 0 ){
                    perror("erreur lecture taskid") ;
                    free_reply(rep) ;
                    return NULL ; 

                }              
            default : 
                fprintf(stderr, "Opcode non géré\n");
                break;
        }
    }
    return rep;
}

static int parse_list_ranges(const char *s, int max, uint64_t *out_bits) {
    if (!s || !out_bits) {
        return -1;
    }

    if (strcmp(s, "*") == 0) {
        if (max >= 64) {
            return -1;
        }
        *out_bits = (max == 64) ? ~0ULL : ((1ULL << max) - 1ULL);
        return 0;
    }
    if (strcmp(s, "-") == 0) {
        *out_bits = 0;
        return 0;
    }

    uint64_t bits = 0;

    // copie modifiable
    char *dup = strdup(s);
    if (!dup) {
        return -1;
    }

    char *save = NULL;
    for (char *tok = strtok_r(dup, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
        // trim espaces
        while (isspace((unsigned char)*tok)) {
            tok++;
        }
        char *endsp = tok + strlen(tok);
        while (endsp > tok && isspace((unsigned char)endsp[-1])) {
            *--endsp = '\0';
        }

        if (*tok == '\0') { 
            free(dup);
            return -1;
        }

        char *dash = strchr(tok, '-');
        long a, b;

        if (!dash) {
            char *end = NULL;
            a = strtol(tok, &end, 10);
            if (!tok[0] || (end && *end != '\0')) { free(dup); return -1; }
            b = a;
        } else {
            *dash = '\0';
            char *right = dash + 1;

            char *end1 = NULL;
            char *end2 = NULL;
            a = strtol(tok, &end1, 10);
            b = strtol(right, &end2, 10);

            if (!tok[0] || !right[0] || (end1 && *end1 != '\0') || (end2 && *end2 != '\0')) {
                free(dup);
                return -1;
            }
        }

        if (a < 0 || b < 0 || a > b || b >= max) {
            free(dup);
            return -1;
        }

        for (long i = a; i <= b; i++) {
            bits |= (1ULL << i);
        }
    }

    free(dup);
    *out_bits = bits;
    return 0;
}

static int build_timing_from_flags(int has_timing, int have_m, const char *m_str, int have_H, const char *H_str, int have_d, const char *d_str, timing *out_t) {
    if (!out_t) {
        return -1;
    }
    memset(out_t, 0, sizeof(*out_t));

    if (!has_timing) {
        // "no timing" => 0 partout
        out_t->minutes = 0;
        out_t->hours = 0;
        out_t->daysOfWeek = 0;
        return 0;
    }

    // si l'utilisateur a donné au moins un champ, il faut les 3
    if (have_m || have_H || have_d) {
        if (!(have_m && have_H && have_d)) {
            fprintf(stderr, "Timing incomplet: il faut -m -H -d ensemble (ou rien, ou -n)\n");
            return -1;
        }

        uint64_t mb=0, Hb=0, db=0;
        if (parse_list_ranges(m_str, 60, &mb) < 0) {
            fprintf(stderr, "Bad -m\n"); 
            return -1; 
        }
        if (parse_list_ranges(H_str, 24, &Hb) < 0) {
            fprintf(stderr, "Bad -H\n");
            return -1;
        }
        if (parse_list_ranges(d_str,  7, &db) < 0) {
            fprintf(stderr, "Bad -d\n");
            return -1;
        }

        out_t->minutes = mb;               // uint64_t (bits 0..59)
        out_t->hours = (uint32_t)Hb;       // bits 0..23
        out_t->daysOfWeek = (uint8_t)db;   // bits 0..6
        return 0;
    }

    // défaut: "*" partout
    out_t->minutes = (1ULL << 60) - 1ULL;
    out_t->hours = (1U << 24) - 1U;
    out_t->daysOfWeek = 0x7F;
    return 0;
}


static int build_arguments_from_argv(arguments *a, int argc, char **argv) {
    if (!a) {
        return -1;
    }
    memset(a, 0, sizeof(*a));

    a->argc = (uint32_t)argc;
    a->argv = calloc((size_t)argc, sizeof(String *));
    if (!a->argv) {
        return -1;
    }
    for (int i = 0; i < argc; i++) {
        String *s = calloc(1, sizeof(String));
        if (!s) {
            return -1;
        }
        s->length = (uint32_t)strlen(argv[i]);
        s->data = (uint8_t *)strdup(argv[i]); // length exclut '\0' mais data est une C-string
        if (!s->data) {
            return -1;
        }
        a->argv[i] = s;
    }
    return 0;
}

static void free_arguments_local(arguments *a) {
    if (!a) {
        return;
    }
    if (a->argv) {
        for (uint32_t i = 0; i < a->argc; i++) {
            if (a->argv[i]) {
                free_string(a->argv[i]);
            }
        }
        free(a->argv);
    }
    a->argv = NULL;
    a->argc = 0;
}

static task *build_tasks_from_ids(const uint64_t *ids, int nb_ids) {
    task *ts = calloc((size_t)nb_ids, sizeof(task));
    if (!ts) {
        return NULL;
    }
    for (int i = 0; i < nb_ids; i++) {
        ts[i].id = ids[i];
        ts[i].timing = NULL;
        ts[i].cmd = NULL;
    }
    return ts;
}

/**
 * Fonction principale du client Tadmor.
 *
 * Cette fonction implémente le client en ligne de commande qui interagit
 * avec le serveur via des tubes nommés (pipes). Le client permet de :
 *   - lister les tâches planifiées
 *   - afficher les exécutions passées d’une tâche
 *   - récupérer la sortie standard ou d’erreur d’une tâche
 *
 * Le client fonctionne selon le modèle suivant :
 * 1. Analyse des arguments de la ligne de commande avec getopt
 * 2. Détermination du mode d’exécution et de l’ID de tâche si nécessaire
 * 3. Ouverture des tubes nommés request/reply
 * 4. Envoi de la requête au serveur
 * 5. Lecture et désérialisation de la réponse
 * 6. Affichage des résultats ou des erreurs
 * 7. Libération des ressources et fermeture des descripteurs
 *
 * Options supportées :
 *   -p PIPES_DIR   : chemin vers le répertoire contenant les tubes
 *   -l             : lister toutes les tâches (OPCODE_LIST)
 *   -x TASKID      : afficher les exécutions d’une tâche (OPCODE_TIMES)
 *   -o TASKID      : afficher stdout d’une tâche (OPCODE_STDOUT)
 *   -e TASKID      : afficher stderr d’une tâche (OPCODE_STDERR)
 *
 * @param argc Nombre d’arguments
 * @param argv Tableau des arguments
 *
 * @return Code de sortie :
 *         0 si succès
 *         1 si erreur serveur (réponse ANSTYPE_ER)
 *        -1 si erreur côté client (arguments invalides, pipes, etc.)
 */
int main(int argc, char *argv[]) {
    const char *pipes_dir = NULL;
    int opt;
    int mode = 0; // 1=list, 2=times, 3=stdout, 4=stderr, 4=
    uint16_t opcode = 0;
    uint64_t taskid = 0;
    int has_timing = 1;          // par défaut: timing activé
    int have_m = 0;
    int have_H = 0;
    int have_d = 0;
    char *m_str = NULL;          // ex "0,15,30" ou "*" ou "-" selon votre spec
    char *H_str = NULL;          // ex "8-18"
    char *d_str = NULL;          // ex "1-5" (ou 0-6)
    uint16_t combine_type = 0;   // TYPE_SEQUENCE / TYPE_PIPELINE / TYPE_IF

    // -P pipes_dir ; -p = combine pipeline
    while ((opt = getopt(argc, argv, "P:lx:o:e:r:qcspinqm:H:d:")) != -1) {
        switch (opt) {
            case 'P':
                pipes_dir = optarg;
                break;
            case 'l':
                if (mode != 0 || opcode != 0) {
                    usage(argv[0]);
                    return -1;
                }
                mode = 1;
                opcode = OPCODE_LIST;
                break;
            case 'x':
                if (mode != 0 || opcode != 0) {
                    usage(argv[0]);
                    return -1;
                }
                mode = 2;
                taskid = strtoull(optarg, NULL, 10);
                opcode = OPCODE_TIMES;
                break;
            case 'o':
                if (mode != 0 || opcode != 0) {
                    usage(argv[0]);
                    return -1;
                }
                mode = 3;
                taskid = strtoull(optarg, NULL, 10);
                opcode = OPCODE_STDOUT;
                break;
            case 'e':
                if (mode != 0 || opcode != 0) {
                    usage(argv[0]);
                    return -1;
                }
                mode = 4;
                taskid = strtoull(optarg, NULL, 10);
                opcode = OPCODE_STDERR;
                break;
            
            case 'r':
                if (mode != 0 || opcode != 0) { usage(argv[0]); return 1; }
                mode = 5; taskid = strtoull(optarg, NULL, 10); opcode = OPCODE_REMOVE;
                break;

            case 'q':
                if (mode != 0 || opcode != 0) { usage(argv[0]); return 1; }
                mode = 6; opcode = OPCODE_TERMINATE;
                break;

            case 'c':
                if (mode != 0 || opcode != 0) { usage(argv[0]); return 1; }
                mode = 7; opcode = OPCODE_CREATE;
                break;

            case 's':
                if (mode != 0 || opcode != 0) { usage(argv[0]); return 1; }
                mode = 8; opcode = OPCODE_COMBINE;
                combine_type = TYPE_SEQUENCE;
                break;

            case 'p':
                if (mode != 0 || opcode != 0) { usage(argv[0]); return 1; }
                mode = 9; opcode = OPCODE_COMBINE;
                combine_type = TYPE_PIPELINE;
                break;

            case 'i':
                if (mode != 0 || opcode != 0) { usage(argv[0]); return 1; }
                mode = 10; opcode = OPCODE_COMBINE;
                combine_type = TYPE_IF;
                break;

            /* options timing */
            case 'n':
                has_timing = 0;
                break;

            case 'm':
                have_m = 1;
                m_str = optarg;
                break;

            case 'H':
                have_H = 1;
                H_str = optarg;
                break;

            case 'd':
                have_d = 1;
                d_str = optarg;
                break;

            default:
                usage(argv[0]);
                return 1;
        }
    }

    if (mode == 0 || opcode == 0) {
        usage(argv[0]);
        return -1;
    }

    int argc_rem = argc - optind;
    char **rest = argv + optind;
    char **cmd_argv = NULL;
    int cmd_argc = 0;
    uint64_t *ids = NULL;
    int nb_ids = 0;

    if (mode == 1 || mode == 2 || mode == 3 || mode == 4 || mode == 5 || mode == 6) {
        if (argc_rem != 0) {
            fprintf(stderr, "Arguments en trop.\n");
            usage(argv[0]);
            return 1;
        }
    }

    if (mode == 7) { // CREATE
        if (argc_rem < 1) {
            fprintf(stderr, "CREATE: il manque CMD\n");
            usage(argv[0]);
            return 1;
        }
        cmd_argv = rest;
        cmd_argc = argc_rem;
    }

    if (mode == 8 || mode == 9 || mode == 10) { // COMBINE
        if (argc_rem < 2) {
            fprintf(stderr, "COMBINE: il faut au moins 2 IDs\n");
            usage(argv[0]);
            return 1;
        }

        if (combine_type == TYPE_IF && argc_rem > 3) {
            fprintf(stderr, "COMBINE IF: maximum 3 IDs (cond then [else])\n");
            return 1;
        }

        ids = calloc(argc_rem, sizeof(uint64_t));
        if (!ids) { 
            perror("calloc"); 
            return 1; 
        }

        for (int i = 0; i < argc_rem; i++) {
            char *end = NULL;
            unsigned long long v = strtoull(rest[i], &end, 10);
            if (!rest[i][0] || (end && *end != '\0')) {
                fprintf(stderr, "ID invalide: %s\n", rest[i]);
                free(ids);
                return 1;
            }
            ids[i] = (uint64_t)v;
        }

        nb_ids = argc_rem;
    }

    if (!has_timing && (have_m || have_H || have_d)) {
        fprintf(stderr, "Option -n incompatible avec -m/-H/-d\n");
        free(ids);
        return 1;
    }

    if ((have_m || have_H || have_d || !has_timing) && !(mode == 7 || mode == 8 || mode == 9 || mode == 10)) {
        fprintf(stderr, "Options timing uniquement avec -c ou (-s|-p|-i)\n");
        free(ids);
        return 1;
    }

    timing t;
    if (build_timing_from_flags(has_timing, have_m, m_str, have_H, H_str, have_d, d_str, &t) < 0) {
        free(ids);
        return 1;
    }

    arguments a;
    memset(&a, 0, sizeof(a));

    task *comb_tasks = NULL;
    uint16_t nb_tasks_u16 = 0;

    if (mode == 7) {
        if (build_arguments_from_argv(&a, cmd_argc, cmd_argv) < 0) {
            fprintf(stderr, "Erreur build arguments\n");
            free(ids);
            return 1;
        }
    }

    if (mode == 8 || mode == 9 || mode == 10) {
        comb_tasks = build_tasks_from_ids(ids, nb_ids);
        if (!comb_tasks) {
            fprintf(stderr, "Erreur build tasks\n");
            free_arguments_local(&a);
            free(ids);
            return 1;
        }
        nb_tasks_u16 = (uint16_t)nb_ids;

        (void)combine_type;
    }

    char default_pipes_dir[PATH_MAX];
    if (!pipes_dir) {
        snprintf(default_pipes_dir, sizeof(default_pipes_dir), "pipes");
        pipes_dir = default_pipes_dir;
    }

    int req_fd;
    int rep_fd;

    if(open_pipes(pipes_dir, &req_fd, &rep_fd) < 0) {
        perror("open pipes");
        free(comb_tasks);
        free_arguments_local(&a);
        free(ids);
        return -1;
    }

    int sr = 0;
    if (opcode == OPCODE_LIST || opcode == OPCODE_TIMES || opcode == OPCODE_STDOUT || opcode == OPCODE_STDERR) {
        sr = send_request(opcode, req_fd, taskid);
        if (sr < 0) {
            fprintf(stderr, "send_request fail\n");
            close(req_fd); close(rep_fd);
            free(comb_tasks);
            free_arguments_local(&a);
            free(ids);
            return 1;
        }
    } else {
        // REMOVE / TERMINATE / CREATE / COMBINE
        // ne pas utiliser la valeur de retour (send_request_full ne retourne pas forcément)
        send_request_full(opcode, req_fd, taskid,
                          (mode == 7 ? &a : NULL),
                          t,
                          (mode == 8 || mode == 9 || mode == 10) ? nb_tasks_u16 : 0,
                          (mode == 8 || mode == 9 || mode == 10) ? comb_tasks : NULL);
    }

    int exit_code = 0;
    reply *rep = read_reply(opcode, rep_fd);
    if (!rep) {
        fprintf(stderr, "read_reply fail\n");
        close(req_fd); close(rep_fd);
        free(comb_tasks);
        free_arguments_local(&a);
        free(ids);
        return 1;
    }

    print_reply(opcode, rep);

    if (rep->anstype == ANSTYPE_ER) exit_code = 1;
    
    free_reply(rep);

    close(req_fd);
    close(rep_fd);

    free(comb_tasks);
    free_arguments_local(&a);
    free(ids);

    return exit_code;
}
