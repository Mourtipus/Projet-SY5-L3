#ifndef TASK_H
#define TASK_H
#include <stdint.h>
#include <time.h>

/* Types de commandes pour le Ticket 20 */
#define TYPE_SI 0x5349 // Simple (SI)
#define TYPE_SQ 0x5351 // Séquence (SQ)
#define TYPE_PL 0x504c // Pipeline (PL) - Nouveau
#define TYPE_IF 0x4946 // Conditionnelle (IF) - Nouveau

typedef struct
{
    uint32_t LENGTH;
    uint8_t *DATA;
} string;

typedef struct
{
    uint64_t MINUTES;
    uint32_t HOURS;
    uint8_t DAYSOFWEEK;
} timing;

typedef struct
{
    uint32_t ARGC;
    string *ARGV;
} arguments;

typedef struct command command;

typedef struct
{
    uint32_t NBCMDS;
    command *CMD;
} complex_command;

/* Structure pour le nouveau type IF */
typedef struct
{
    struct command *condition;
    struct command *then_branch;
    struct command *else_branch;
} conditional_command;

struct command
{
    uint16_t TYPE;

    union
    {
        arguments ARGS; /*avec l'union on allouee/réserve un bloc pour le plus gros des deux*/
        complex_command CMD; // Utilisé pour SQ et PL
        conditional_command IF; // Utilisé pour le type IF
    } content;
};

typedef struct
{
    int64_t time;
    uint16_t exitcode; /*cette struct va fournir les infos pour créer le fichier timed-exitcodes que le démon doit lire, ce fichier contient les dates et heures d'exécution des taches*/

} task_date;

typedef struct
{
    uint64_t task_id;
    timing task_timing;   /*savoir quand la tâche a été exécuté*/
    command task_command; /*la commande qui doit être exécuté*/
    task_date *date;      /*^pointe vers un tableau qui contient les données lues du fichier timed-exitcodes*/
    uint32_t nbruns;
    string *l_stdout;       /*dernière sortie standard lue*/
    string *l_stderr;       /*dernière sortie erreur lue*/
    char task_dir[1024];    /*chemin du dossier de la tache*/
    time_t last_run_minute; /*eviter les double execution*/

} task_t;

#endif