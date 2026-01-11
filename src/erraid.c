#include "erraid.h"
#include "calendar.h"
#include "analyzer.h"
#include "executor.h"
#include "communication.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <fcntl.h>

static void run_daemon(erraid_daemon_t *daemon)
{
    daemon->is_running = 1;
    time_t now = time(NULL);
    time_t current_minute = now / 60;

    for (uint32_t i = 0; i < daemon->nbtasks; i++)
    {
        daemon->tasks[i]->last_run_minute = current_minute;
    }

    while (daemon->is_running)
    {
        now = time(NULL);
        current_minute = now / 60;

        for (uint32_t i = 0; i < daemon->nbtasks; i++)
        {
            task_t *t = daemon->tasks[i];

            if (t->last_run_minute == current_minute)
                continue;

            if (correct_time(&t->task_timing))
            {

                pid_t pid = fork();
                if (pid == -1)
                {
                    perror("fork (scheduler)");
                }
                else if (pid == 0)
                {
                    execute_task(t, 1);
                    _exit(0);
                }

                t->last_run_minute = current_minute;
            }
        }

        while (waitpid(-1, NULL, WNOHANG) > 0)
            ;
        int seconds_to_wait = 60 - (time(NULL) % 60);
        int timeout_ms = seconds_to_wait * 1000;
        int ret = run_poll_loop(daemon, timeout_ms);

        if (ret == -1)
        {
            perror("run_poll_loop");
            daemon->is_running = 0;
            break;
        }
    }
}

void daemonize()
{
    pid_t pid = fork();

    if (pid < 0)
    {
        perror("fork");
        exit(EXIT_FAILURE);
    }

    if (pid > 0)
    {
        exit(EXIT_SUCCESS);
    }

    if (setsid() < 0)
    {
        perror("setsid");
        exit(EXIT_FAILURE);
    }

    // On change le répertoire de travail vers la racine pour ne pas bloquer un montage
    chdir("/");

    // On ferme les entrées/sorties standards et on les redirige vers /dev/null
    int fd = open("/dev/null", O_RDWR);
    if (fd != -1)
    {
        dup2(fd, STDIN_FILENO);
        dup2(fd, STDOUT_FILENO);
        dup2(fd, STDERR_FILENO);
        if (fd > 2)
            close(fd);
    }

    // On réinitialise le masque de création de fichiers
    umask(0);
}

int main(int argc, char *argv[])
{
    int foreground = 0;

    erraid_daemon_t *daemon = calloc(1, sizeof(erraid_daemon_t));
    if (!daemon)
    {
        perror("calloc daemon");
        return 1;
    }

    // chemin racine (-r)
    // par défaut : /tmp/$USER/erraid
    snprintf(daemon->dir_path, sizeof(daemon->dir_path), "/tmp/%s/erraid", getenv("USER"));

    snprintf(daemon->pipes_dir_path, sizeof(daemon->pipes_dir_path), "%s/pipes", daemon->dir_path); // creation dossier pipes

    int opt;
    while ((opt = getopt(argc, argv, "R:P:Fq")) != -1)
    {
        switch (opt)
        {
        case 'R':
            strncpy(daemon->dir_path, optarg, sizeof(daemon->dir_path) - 1);
            daemon->dir_path[sizeof(daemon->dir_path) - 1] = '\0';
            snprintf(daemon->pipes_dir_path, sizeof(daemon->pipes_dir_path), "%s/pipes", daemon->dir_path);
            break;
        case 'P':
            strncpy(daemon->pipes_dir_path, optarg, sizeof(daemon->pipes_dir_path) - 1);
            daemon->pipes_dir_path[sizeof(daemon->pipes_dir_path) - 1] = '\0';
            break;
        case 'F':
            foreground = 1;
            break;
        case 'q':
            printf("Arrêt du démon demandé.\n");
            free(daemon);
            return 0;
        default:
            fprintf(stderr, "Usage: %s [-R RUN_DIR] [-P PIPES_DIR] [-F]\n", argv[0]);
            free(daemon);
            return 1;
        }
    }

    if (!foreground)
    {
        daemonize();
    }

    // initialisation des pipes
    if (setup_pipes(daemon) != 0)
    {
        fprintf(stderr, "Erreur initialisation pipes.\n");
        free(daemon);
        return 1;
    }

    // On charge chaque tache avant de lancer le demon
    if (load_all_tasks(daemon) != 0)
    {
        fprintf(stderr, "[erraid] Erreur critique lors du chargement.\n");
        free(daemon);
        return 1;
    }

    // Puis on lance le démon
    run_daemon(daemon);

    free(daemon);
    return 0;
}
