#include "executor.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <string.h>
#include <errno.h>


//convertisseur pour execvp (execvp(const char *file, char *const argv[])) (string en char)
static char **args_to_argv(arguments *args) {
    if (args->ARGC == 0){
        return NULL;
    }
    char **tmp = malloc((args->ARGC + 1) * sizeof(char *));
    if (tmp==NULL){ 
        return NULL;
    }
    for (uint32_t i = 0; i < args->ARGC; i++){
        tmp[i] = (char *)args->ARGV[i].DATA;
    }
    tmp[args->ARGC] = NULL;
    return tmp;
}


int execute_simple_task(task_t *task, arguments *args) {

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return -1;
    }

    if (pid == 0) {
        char stdout_path[1024];
        char stderr_path[1024];

        snprintf(stdout_path, sizeof(stdout_path), "%s/stdout", task->task_dir);
        snprintf(stderr_path, sizeof(stderr_path), "%s/stderr", task->task_dir);

        /*stdout*/
        int fd_out = open(stdout_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd_out < 0) {
            perror("open stdout");
            _exit(1);
        }
        dup2(fd_out, STDOUT_FILENO);
        close(fd_out);

        /*stderr */
        int fd_err = open(stderr_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd_err < 0) {
            perror("open stderr");
            _exit(2);
        }
        dup2(fd_err, STDERR_FILENO);
        close(fd_err);

        char **argv = args_to_argv(args);
        if (argv==NULL) {
            fprintf(stderr, "pas d'arguments\n");
            _exit(3);
        }

        execvp(argv[0], argv);
        perror("execvp");
        _exit(2);
    }

    int status;
    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
        return -1;
    }

    if (WIFEXITED(status))
        return WEXITSTATUS(status);

    return -1; 
}
