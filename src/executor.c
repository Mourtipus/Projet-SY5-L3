#include "executor.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <string.h>
#include <errno.h>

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
        int fd_out = open(stdout_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd_out < 0)
        {
            perror("open stdout");
            _exit(1);
        }
        dup2(fd_out, STDOUT_FILENO);
        close(fd_out);

        /*stderr */
        int fd_err = open(stderr_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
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

    int exit_code;
    if (WIFEXITED(status))
        exit_code = WEXITSTATUS(status);
    else
        exit_code = 255;

    char log_path[1024];
    snprintf(log_path, sizeof(log_path), "%s/times-exitcodes", task->task_dir); // on construit le chemin pour stocker le resultat de l'execution dans times-exitcodes

    int fd_log = open(log_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd_log >= 0)
    {

        time_t horaire = time(NULL); // on recupere l'heure a laquel la tache s'est finie

        uint64_t horaire_be = htobe64(horaire); // on converti en big endian
        uint16_t code_be = htobe16(exit_code);  // on converti en big endian

        write(fd_log, &horaire_be, sizeof(horaire_be));
        write(fd_log, &code_be, sizeof(code_be)); // puis on ecrit l'heure et le code de sortie dans le fichier
        close(fd_log);                            // fermeture du fichier
    }

    return exit_code;
}
