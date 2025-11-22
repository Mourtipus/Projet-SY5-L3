#include "executor.h"
#include "task.h" // Indispensable pour accéder à task_dir

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <string.h>
#include <errno.h>
#include <endian.h>
#include <time.h>

/*
 * Convertit la structure arguments en char** pour execvp.
 */
static char **args_to_argv(arguments *args)
{
    if (args->ARGC == 0)
        return NULL;

    // +1 pour le NULL final
    char **tmp = malloc((args->ARGC + 1) * sizeof(char *));
    if (tmp == NULL)
        return NULL;

    for (uint32_t i = 0; i < args->ARGC; i++)
    {
        tmp[i] = (char *)args->ARGV[i].DATA;
    }
    tmp[args->ARGC] = NULL;

    return tmp;
}

/*
 * Helper : Vide (TRUNC) les fichiers logs.
 * Appelé UNE SEULE FOIS au début de l'exécution de la tâche racine.
 */
static void Viderlogs(task_t *task)
{
    char path[1024];

    // Vider stdout
    snprintf(path, sizeof(path), "%s/stdout", task->task_dir);
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0)
        close(fd);

    // Vider stderr
    snprintf(path, sizeof(path), "%s/stderr", task->task_dir);
    int fd2 = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd2 >= 0)
        close(fd2);
}

/*
 * Exécute une tâche simple, une seule  commande type echo ou date. Sera appelé dans une boucle si séquence.
 */
int execute_simple_task(task_t *task, arguments *args)
{
    pid_t pid = fork();
    if (pid < 0)
    {
        perror("fork");
        return -1;
    }

    if (pid == 0)
    { // Processus Enfant
        char stdout_path[1024];
        char stderr_path[1024];

        snprintf(stdout_path, sizeof(stdout_path), "%s/stdout", task->task_dir);
        snprintf(stderr_path, sizeof(stderr_path), "%s/stderr", task->task_dir);

        // stdout
        int fd_out = open(stdout_path, O_WRONLY | O_CREAT | O_APPEND, 0644); // on utilise append ici pour pas ecraser les autres commandes déja faite de la séquence ex : echo "..." date ...
        if (fd_out < 0)
        {
            perror("open stdout");
            _exit(1);
        }
        dup2(fd_out, STDOUT_FILENO);
        close(fd_out);

        // stderr
        int fd_err = open(stderr_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd_err < 0)
        {
            perror("open stderr");
            _exit(2);
        }
        dup2(fd_err, STDERR_FILENO);
        close(fd_err);

        char **argv = args_to_argv(args);
        if (argv == NULL)
        {
            fprintf(stderr, "pas d'arguments\n");
            _exit(3);
        }

        execvp(argv[0], argv);

        // Si on arrive ici, execvp a échoué
        perror("execvp");
        free(argv);
        _exit(127);
    }

    // Processus Père
    int status;
    if (waitpid(pid, &status, 0) < 0)
    {
        perror("waitpid");
        return -1;
    }

    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    else
        return 0xFFFF;
}

/*
 * Fonction  qui execute des taches (Sequence ou Simple)
 Si is_root = 1 alors ca vide les logs au début, et écrit dans times-exitcodes à la fin.
 Si is_root = 0 on appel recursivement la fonction sans toucher aux fichier logs
 */
int execute_task(task_t *task, int is_root)
{
    // 1. Si c'est la tâche racine, on vide les fichiers stdout et stderr pour pas se retrouver avec dans stdout la sortie standars dupliqué si la tache est executé plusieurs fois
    if (is_root)
    {
        Viderlogs(task);
    }

    int last_exit = 0;
    uint16_t type = task->task_command.TYPE;

    // Si c'est une tache simple
    if (type == 0x5349)
    {
        last_exit = execute_simple_task(task, &task->task_command.content.ARGS); // si c'est une tache simple on appelle directement la fonction execute_simple_task qui execute des tache simple
    }
    // si c'est une séquence de tache
    else if (type == 0x5351)
    {
        complex_command *seq = &task->task_command.content.CMD;

        for (uint32_t i = 0; i < seq->NBCMDS; i++) // on cree une sous tache pour chaque commande dans la séquence ce qui va permettre de les utiliser comme des taches (va permettre de gerer le cas ou une séquence contient une séquence)
        {
            task_t temp = *task;             // on copie la tache parent qui contient toute les infos
            temp.task_command = seq->CMD[i]; // puis on remplace la commande de la tache parent par la i-eme tache de la séquence

            // Appel récursif avec is_root = 0
            // (Pour ne pas effacer stdout/stderr et ne pas logger chaque étape)
            last_exit = execute_task(&temp, 0); // et on l'execute en appelant recursivement la fonction avec is_root = 0 , on va donc executer chaque tache de la séquence sans vider a chaque fois et on enregistre le dernier code de retour

            if (last_exit == -1)
                break;
        }
    }
    else
    {
        fprintf(stderr, "Type de commande inconnu\n");
        return -1;
    }

    // Si erreur interne, on sort sans logger
    if (last_exit == -1)
        return -1;

    //. Si c'est la tâche racine, on ecrit ensuit le dernier code de retour dans times-exitcodes ainsi que l'heure a laquelle la tache a finit de s'executer
    if (is_root)
    {
        char log_path[1024];
        snprintf(log_path, sizeof(log_path), "%s/times-exitcodes", task->task_dir);

        int fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd >= 0)
        {
            time_t horaire = time(NULL);                      // on recupere l'heure a laquel la tache s'est finie
            uint64_t horaire_be = htobe64((uint64_t)horaire); // on converti en big endian
            uint16_t code_be = htobe16((uint16_t)last_exit);

            write(fd, &horaire_be, sizeof(horaire_be));
            write(fd, &code_be, sizeof(code_be)); // puis on ecrit l'heure et le code de retour dans le fichier times-exitcodes
            close(fd);
        }
        else
        {
            perror("open times-exitcodes");
        }
    }

    return last_exit;
}