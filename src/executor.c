#include "executor.h"
#include "task.h" 

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <string.h>
#include <errno.h>
#include <endian.h>
#include <time.h>
#define MAX 4096

//convertisseur pour utliser execvp (execvp(const char *file, char *const argv[])) (string en char**)
static char **args_to_argv(arguments *args){
    if (args->ARGC == 0){
        return NULL;
    }
    char **tmp = malloc((args->ARGC + 1) * sizeof(char *));
    if (tmp == NULL){
        return NULL;
    }
    for (uint32_t i = 0; i < args->ARGC; i++){
        tmp[i] = (char *)args->ARGV[i].DATA;
    }
    tmp[args->ARGC] = NULL;

    return tmp;
}


static void Viderlogs(task_t *task){
    char path[MAX];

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

//execute une tache simple
int execute_simple_task(task_t *task, arguments *args){
    pid_t pid = fork();
    if (pid < 0){
        perror("fork");
        return -1;
    }

    if (pid == 0){ // Processus Enfant
        char stdout_path[MAX];
        char stderr_path[MAX];

        snprintf(stdout_path, sizeof(stdout_path), "%s/stdout", task->task_dir); // chemin sortie
        snprintf(stderr_path, sizeof(stderr_path), "%s/stderr", task->task_dir); // chemin erreur

        // stdout
        int fd_out = open(stdout_path, O_WRONLY | O_CREAT | O_APPEND, 0644); // on utilise append ici pour pas ecraser les autres commandes déja faite de la séquence ex : echo "..." date ...
        if (fd_out < 0){
            perror("open stdout");//redirection sortie standard vers le fichier
            _exit(1);
        }
        dup2(fd_out, STDOUT_FILENO);
        close(fd_out);

        // stderr
        int fd_err = open(stderr_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd_err < 0){
            perror("open stderr");
            _exit(2);
        }
        dup2(fd_err, STDERR_FILENO); //redirection sortie erreur vers le fichier
        close(fd_err);

        char **argv = args_to_argv(args); //  convertit pour utiliser execvp
        if (argv == NULL){
            fprintf(stderr, "pas d'arguments\n");
            _exit(3);
        }

        execvp(argv[0], argv);

        // Si on arrive ici, execvp a échoué
        perror("execvp");
        free(argv);
        _exit(2);
    }

    // Processus Père
    int status;
    if (waitpid(pid, &status, 0) < 0){
        perror("waitpid");
        return -1;
    }

    if (WIFEXITED(status)){ //Si l’enfant s’est terminé normalement
        return WEXITSTATUS(status);
    }
    else{
        return 0xFFFF;
    }
}

/*
 Fonction  qui execute des taches (Sequence ou Simple)
 Si is_root = 1 alors ca vide les logs au début, et écrit dans times-exitcodes à la fin.
 Si is_root = 0 on appel recursivement la fonction sans toucher aux fichier logs
 */
int execute_task(task_t *task, int is_root) {
    // Si c'est la tâche racine, on vide les fichiers stdout et stderr
    if (is_root) {
        Viderlogs(task);
    }

    int last_exit = 0;
    uint16_t type = task->task_command.TYPE;

 
    if (type == 0x5349) {
        last_exit = execute_simple_task(task, &task->task_command.content.ARGS);
    } 
  
    else if (type == 0x5351) {
        complex_command *seq = &task->task_command.content.CMD;
        for (uint32_t i = 0; i < seq->NBCMDS; i++) {
            task_t temp = *task;
            temp.task_command = seq->CMD[i];
            last_exit = execute_task(&temp, 0); // Appel récursif sans vider les logs
            if (last_exit == -1) break;
        }
    }

    else if (type == 0x504c) {
        // On délègue à une fonction auxiliaire pour gérer les tubes
        last_exit = execute_pipeline(task, &task->task_command.content.CMD);
    }
    else if (type == 0x4946) {
        task_t temp = *task;
        
        // Exécution de la condition
        temp.task_command = *task->task_command.content.IF.condition;
        int res_cond = execute_task(&temp, 0);
        
        if (res_cond == 0) {
            temp.task_command = *task->task_command.content.IF.then_branch;
            last_exit = execute_task(&temp, 0);
        } else if (task->task_command.content.IF.else_branch != NULL) {
            temp.task_command = *task->task_command.content.IF.else_branch;
            last_exit = execute_task(&temp, 0);
        }
    }
    else {
        fprintf(stderr, "Type de commande inconnu : 0x%04X\n", type);
        return -1;
    }

    if (last_exit == -1) return -1;

    // Journalisation finale si c'est la racine
    if (is_root) {
        char log_path[MAX];
        snprintf(log_path, sizeof(log_path), "%s/times-exitcodes", task->task_dir);
        int fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd >= 0) {
            time_t horaire = time(NULL);
            uint64_t horaire_be = htobe64((uint64_t)horaire);
            uint16_t code_be = htobe16((uint16_t)last_exit);
            write(fd, &horaire_be, sizeof(horaire_be));
            write(fd, &code_be, sizeof(code_be));
            close(fd);
        } else {
            perror("open times-exitcodes");
        }
    }

    return last_exit;
}

static int execute_pipeline(task_t *task, complex_command *pl) {
    int n = pl->NBCMDS;
    int pipefds[2 * (n - 1)];
    for (int i = 0; i < n - 1; i++) {
        if (pipe(pipefds + i * 2) < 0) return -1;
    }

    int last_pid = -1;
    for (int i = 0; i < n; i++) {
        pid_t pid = fork();
        if (pid == 0) {
            if (i > 0) dup2(pipefds[(i - 1) * 2], STDIN_FILENO);
            if (i < n - 1) dup2(pipefds[i * 2 + 1], STDOUT_FILENO);
            for (int j = 0; j < 2 * (n - 1); j++) close(pipefds[j]);

            task_t sub = *task;
            sub.task_command = pl->CMD[i];
            _exit(execute_task(&sub, 0));
        }
        last_pid = pid;
    }

    for (int i = 0; i < 2 * (n - 1); i++) close(pipefds[i]);
    int status, exit_code = 0;
    for (int i = 0; i < n; i++) {
        int res = wait(&status);
        if (res == last_pid) exit_code = WEXITSTATUS(status);
    }
    return exit_code;
}