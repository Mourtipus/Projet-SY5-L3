#include "executor.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <string.h>
#include <errno.h>
#include <endian.h>
#include <time.h>

// convertisseur pour execvp (execvp(const char *file, char *const argv[])) (string en char)
static char **args_to_argv(arguments *args)
{
    if (args->ARGC == 0)
    {
        return NULL;
    }
    char **tmp = malloc((args->ARGC + 1) * sizeof(char *));
    if (tmp == NULL)
    {
        return NULL;
    }
    for (uint32_t i = 0; i < args->ARGC; i++)
    {
        tmp[i] = (char *)args->ARGV[i].DATA;
    }
    tmp[args->ARGC] = NULL;
    return tmp;
}

int execute_simple_task(task_t *task, arguments *args)
{

    pid_t pid = fork();
    if (pid < 0)
    {
        perror("fork");
        return -1;
    }

    if (pid == 0)
    {
        char stdout_path[1024];
        char stderr_path[1024];

        snprintf(stdout_path, sizeof(stdout_path), "%s/stdout", task->task_dir);
        snprintf(stderr_path, sizeof(stderr_path), "%s/stderr", task->task_dir);

        /*stdout*/
        int fd_out = open(stdout_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd_out < 0)
        {
            perror("open stdout");
            _exit(1);
        }
        dup2(fd_out, STDOUT_FILENO);
        close(fd_out);

        /*stderr */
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
        perror("execvp");
        _exit(2);
    }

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

int execute_task(task_t *task)
{
    int last_exit = 0;
    uint16_t type = task->task_command.TYPE;

    if (type == 0x5349) // SI
    {
        last_exit = execute_simple_task(task, &task->task_command.content.ARGS); // si c'est une tache simple on appelle la fonction execute simple qui execute des tache simple
    }
    else if (type == 0x5351) // si c'est une séquence de tache
    {
        complex_command *seq = &task->task_command.content.CMD;

        for (uint32_t i = 0; i < seq->NBCMDS; i++) // on cree une sous tache pour chaque commande dans la séquence ce qui va permettre de les utiliser comme des taches (va permettre de gerer le cas ou une séquence contient une séquence)
        {
            task_t temp = *task;             // on copie la tache parent qui contient toute les infos
            temp.task_command = seq->CMD[i]; // puis on remplace la commande de la tache parent par la i-eme tache de la séquence
            last_exit = execute_task(&temp); // et on l'execute en appelant recursivement la fonction, on va donc executer chaque tache de la séquence et on enregistre le dernier code de retour
        }
    }
    else
    {
        fprintf(stderr, "Type de commande inconnu\n");
        return -1;
    }

    if (last_exit == -1)
    {
        fprintf(stderr, "Erreur du démon pendant l'exécution de la tâche\n");
        return -1;
    }

    // on ecrit ensuit le dernier code de retour dans times-exitcodes ainsi que l'heure a laquelle la tache a finit de s'executer
    char log_path[1024];
    snprintf(log_path, sizeof(log_path), "%s/times-exitcodes", task->task_dir); // on construit le chemin pour stocker le resultat de l'execution dans times-exitcodes

    int fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0)
    {
        time_t horaire = time(NULL);            // on recupere l'heure a laquel la tache s'est finie
        uint64_t horaire_be = htobe64(horaire); // on converti en big endian
        uint16_t code_be = htobe16(last_exit);

        write(fd, &horaire_be, sizeof(horaire_be));
        write(fd, &code_be, sizeof(code_be)); // puis on ecrit l'heure et le code de retour dans le fichier times-exitcodes
        close(fd);
    }

    return last_exit;
}
