#include "erraid.h"
#include "calendar.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <string.h> // Ajout pour strcmp et getenv
#include "executor.h"
#include "analyzer.h" // Ajout pour load_all_tasks

void run_d(erraid_daemon_t *daemon)
{
    daemon->is_running = 1;
    while (daemon->is_running)
    {
        time_t now = time(NULL);
        time_t current_minute = now / 60;

        printf("[Daemon] Vérification des tâches à exécuter pour la minute %ld\n", current_minute);

        for (uint32_t i = 0; i < daemon->nbtasks; i++)
        {
            task_t *current_task = daemon->tasks[i];

            // on evite d'avoir deux executions a la meme minute
            if (current_task->last_run_minute == current_minute)
            {
                continue;
            }

            // Vérifier si c'est le bon moment
            if (correct_time(&current_task->task_timing))
            {
                printf("[Daemon] Exécution de la tâche %llu\n", current_task->task_id);

                // execute_task gère récursivement les tâches simples (SI) et les séquences (SQ)
                execute_task(current_task);

                current_task->last_run_minute = current_minute;
            }
        }

        // Attendre le début de la prochaine minute
        sleep(60 - (time(NULL) % 60));
    }
}

int main(int argc, char *argv[])
{
    erraid_daemon_t *daemon = calloc(1, sizeof(erraid_daemon_t));
    if (daemon == NULL)
    {
        perror("calloc daemon");
        return 1;
    }

    // --- Gestion des arguments ---
    char *default_path = NULL;
    int opt;

    // Définir le chemin par défaut /tmp/$USER/erraid
    char *user = getenv("USER");
    if (user == NULL)
    {
        fprintf(stderr, "Impossible de trouver la variable d'environnement $USER. Utilisation de /tmp/erraid par défaut.\n");
        default_path = strdup("/tmp/erraid");
    }
    else
    {
        // Allouer assez d'espace pour "/tmp/" + USER + "/erraid" + '\0'
        default_path = malloc(strlen("/tmp/") + strlen(user) + strlen("/erraid") + 1);
        if (default_path)
        {
            sprintf(default_path, "/tmp/%s/erraid", user);
        }
        else
        {
            perror("malloc default_path");
            free(daemon);
            return 1;
        }
    }

    daemon->dir_path = default_path; // Valeur par défaut

    while ((opt = getopt(argc, argv, "r:")) != -1)
    {
        switch (opt)
        {
        case 'r':
            if (daemon->dir_path != default_path)
            {
                // Si -r est spécifié plusieurs fois, on libère le précédent
                free(daemon->dir_path);
            }
            daemon->dir_path = strdup(optarg);
            if (daemon->dir_path == NULL)
            {
                perror("strdup optarg");
                free(default_path);
                free(daemon);
                return 1;
            }
            break;
        default:
            fprintf(stderr, "Usage: %s [-r RUN_DIRECTORY]\n", argv[0]);
            free(default_path);
            free(daemon);
            exit(EXIT_FAILURE);
        }
    }

    // Si -r a été utilisé, daemon->dir_path pointe sur une chaîne allouée par strdup.
    // Si -r n'a pas été utilisé, il pointe sur default_path, qui doit aussi être libéré.

    printf("[Daemon] Démarrage avec le répertoire : %s\n", daemon->dir_path);

    // --- Chargement des tâches ---
    if (load_all_tasks(daemon) != 0)
    {
        fprintf(stderr, "Erreur lors du chargement des tâches.\n");
        free(daemon->dir_path);
        free(daemon);
        return 1;
    }

    // --- Lancement de la boucle principale ---
    run_d(daemon);

    // --- Nettoyage (si run_d se termine un jour) ---
    // (Ici, il faudrait aussi libérer toutes les tâches chargées)
    printf("[Daemon] Arrêt.\n");
    free(daemon->dir_path);
    free(daemon);

    return 0;
}