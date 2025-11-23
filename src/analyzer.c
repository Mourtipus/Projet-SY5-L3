#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

#include "analyzer.h"
#include "serialisation.h"
#include "task.h"
#include "erraid.h"

/*
 * Fonction récursive qui lit un dossier cmd/
 * et remplit une structure command.
 */
int parse_command_directory(const char *cmdpath, command *cmd)
{
    char filepath[1024];
    int fd;

    /* lire le type */
    sprintf(filepath, "%s/type", cmdpath);
    fd = open(filepath, O_RDONLY);
    if (fd < 0)
    {
        perror("open type");
        return -1;
    }

    if (read_uint16_be(fd, &cmd->TYPE) != 0)
    {
        printf("erreur: lecture du type dans %s\n", filepath);
        close(fd);
        return -1;
    }
    close(fd);

    /* SI = simple */
    if (cmd->TYPE == 0x5349)
    {
        sprintf(filepath, "%s/argv", cmdpath);
        fd = open(filepath, O_RDONLY);
        if (fd < 0)
        {
            perror("open argv");
            return -1;
        }

        if (read_arguments(fd, &cmd->content.ARGS) != 0)
        {
            printf("erreur lecture argv dans %s\n", filepath);
            close(fd);
            return -1;
        }

        close(fd);
        return 0;
    }

    /* SQ = sequence */
    else if (cmd->TYPE == 0x5351)
    {
        DIR *d = opendir(cmdpath);
        if (!d)
        {
            perror("opendir cmd folder");
            return -1;
        }

        struct dirent *ent;
        char **names = NULL;
        int nb = 0;

        /* récupérer les sous-dossiers numériques */
        while ((ent = readdir(d)) != NULL)
        {
            if (ent->d_type == DT_DIR &&
                strcmp(ent->d_name, ".") != 0 &&
                strcmp(ent->d_name, "..") != 0)
            {
                int ok = 1;
                for (int i = 0; ent->d_name[i]; i++)
                {
                    if (ent->d_name[i] < '0' || ent->d_name[i] > '9')
                    {
                        ok = 0;
                        break;
                    }
                }
                if (!ok)
                    continue;

                names = realloc(names, (nb + 1) * sizeof(char *));
                names[nb] = strdup(ent->d_name);
                nb++;
            }
        }
        closedir(d);

        for (int i = 0; i < nb; i++)
        {
            for (int j = i + 1; j < nb; j++)
            {
                if (atoi(names[j]) < atoi(names[i]))
                {
                    char *tmp = names[i];
                    names[i] = names[j];
                    names[j] = tmp;
                }
            }
        }

        complex_command *cx = &cmd->content.CMD;
        cx->NBCMDS = nb;
        cx->CMD = malloc(nb * sizeof(command));
        if (!cx->CMD)
        {
            printf("malloc CMD echoue\n");
            return -1;
        }

        /* parser chaque sous-dossier */
        for (int i = 0; i < nb; i++)
        {
            char subdir[1024];
            sprintf(subdir, "%s/%s", cmdpath, names[i]);

            if (parse_command_directory(subdir, &cx->CMD[i]) != 0)
            {
                printf("erreur lecture sous commande %s\n", subdir);
                return -1;
            }

            free(names[i]);
        }
        free(names);

        return 0;
    }

    /* inconnu */
    printf("type de commande inconnu : 0x%X\n", cmd->TYPE);
    return -1;
}

/*
 * Charge toutes les tâches du dossier tasks/
 * et remplit daemon->tasks / daemon->nbtasks
 */
int load_all_tasks(erraid_daemon_t *daemon)
{
    int n;
    char tasksdir[1024];
    n =snprintf(tasksdir,sizeof(tasksdir), "%s/tasks", daemon->dir_path);
    if (n < 0 || (size_t)n >= sizeof(tasksdir)) {
     fprintf(stderr, "Chemin tasks trop long\n");
        return -1;
    }
    DIR *d = opendir(tasksdir);
    if (!d)
    {
        perror("opendir tasks");
        return -1;
    }

    struct dirent *ent;

    daemon->tasks = NULL;
    daemon->nbtasks = 0;

    printf("[Parser] Chargement des taches...\n");

    while ((ent = readdir(d)) != NULL)
    {

        if (ent->d_type != DT_DIR ||
            strcmp(ent->d_name, ".") == 0 ||
            strcmp(ent->d_name, "..") == 0)
        {
            continue;
        }

        /* nouvelle tache */
        daemon->nbtasks++;
        daemon->tasks = realloc(daemon->tasks, daemon->nbtasks * sizeof(task_t *));

        task_t *t = malloc(sizeof(task_t));
        if (!t)
        {
            printf("malloc task echoue\n");
            daemon->nbtasks--;
            continue;
        }
        memset(t, 0, sizeof(task_t));

        t->task_id = strtoull(ent->d_name, NULL, 10);

        char taskpath[1024];
        n = snprintf(taskpath,sizeof(taskpath), "%s/%s", tasksdir, ent->d_name);
        if (n < 0 || (size_t)n >= sizeof(taskpath)) {
             fprintf(stderr, "Chemin tasks trop long\n");
        return -1;
        }

        // --- CORRECTION ---
        // On copie la chaîne DANS le tableau t->task_dir
        // On n'alloue pas un nouveau pointeur.
        strncpy(t->task_dir, taskpath, sizeof(t->task_dir) - 1);
        t->task_dir[sizeof(t->task_dir) - 1] = '\0'; // Sécurité
        // --- FIN CORRECTION ---

        /* timing */
        char tp[1024];
        n = snprintf(tp,sizeof(tp), "%s/timing", taskpath);
        if (n < 0 || (size_t)n >= sizeof(tp)) {
            fprintf(stderr, "Chemin tasks trop long\n");
            return -1;
        }

        int fd = open(tp, O_RDONLY);
        if (fd < 0)
        {
            perror("open timing");
            // free(t->task_dir); // <-- SUPPRIMER (ce n'est pas un pointeur)
            free(t);
            daemon->nbtasks--;
            continue;
        }

        if (read_timing(fd, &t->task_timing) != 0)
        {
            close(fd);
            // free(t->task_dir); // <-- SUPPRIMER
            free(t);
            daemon->nbtasks--;
            continue;
        }
        close(fd);

        /* commande */
        char cmdp[1024];
        n = snprintf(cmdp,sizeof(cmdp), "%s/cmd", taskpath);
        if (n < 0 || (size_t)n >= sizeof(cmdp)) {
             fprintf(stderr, "Chemin tasks trop long\n");
            return -1;
        }

        if (parse_command_directory(cmdp, &t->task_command) != 0)
        {
            // free(t->task_dir); // <-- SUPPRIMER
            free(t);
            daemon->nbtasks--;
            continue;
        }

        daemon->tasks[daemon->nbtasks - 1] = t;
    }

    closedir(d);

    printf("[Parser] Total : %u taches chargees.\n", daemon->nbtasks);
    return 0;
}