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

// convertisseur pour utliser execvp (execvp(const char *file, char *const argv[])) (string en char**)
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

static void Viderlogs(task_t *task)
{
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

// execute une tache simple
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
        char stdout_path[MAX];
        char stderr_path[MAX];

        snprintf(stdout_path, sizeof(stdout_path), "%s/stdout", task->task_dir); // chemin sortie
        snprintf(stderr_path, sizeof(stderr_path), "%s/stderr", task->task_dir); // chemin erreur

        // stdout
        int fd_out = open(stdout_path, O_WRONLY | O_CREAT | O_APPEND, 0644); // on utilise append ici pour pas ecraser les autres commandes déja faite de la séquence ex : echo "..." date ...
        if (fd_out < 0)
        {
            perror("open stdout"); // redirection sortie standard vers le fichier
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
        dup2(fd_err, STDERR_FILENO); // redirection sortie erreur vers le fichier
        close(fd_err);

        char **argv = args_to_argv(args); //  convertit pour utiliser execvp
        if (argv == NULL)
        {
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
    if (waitpid(pid, &status, 0) < 0)
    {
        perror("waitpid");
        return -1;
    }

    if (WIFEXITED(status))
    { // Si l’enfant s’est terminé normalement
        return WEXITSTATUS(status);
    }
    else
    {
        return 0xFFFF;
    }
}

// Fonction pour executer un pipeline (Ticket 22)
static int execute_pipeline(task_t *task, complex_command *pl)
{
    int n = pl->NBCMDS;
    int pipefds[2 * (n - 1)]; // Créer un tableau de tubes

    for (int i = 0; i < n - 1; i++)
    {
        if (pipe(pipefds + i * 2) < 0)
        {
            perror("pipe");
            return -1;
        }
    }

    pid_t last_pid = -1;
    for (int i = 0; i < n; i++)
    {
        pid_t pid = fork();
        if (pid < 0)
        {
            perror("fork pipeline");
            return -1;
        }

        if (pid == 0)
        { // Enfant du pipeline
            // Connecter son stdin au tube de lecture précédent (sauf le premier)
            if (i > 0)
            {
                dup2(pipefds[(i - 1) * 2], STDIN_FILENO);
            }
            // Connecter son stdout au tube d'écriture suivant (sauf le dernier)
            if (i < n - 1)
            {
                dup2(pipefds[i * 2 + 1], STDOUT_FILENO);
            }

            // Fermer les tubes inutilisés ! (Crucial pour éviter les blocages)
            for (int j = 0; j < 2 * (n - 1); j++)
            {
                close(pipefds[j]);
            }

            task_t sub = *task;
            sub.task_command = pl->CMD[i];
            _exit(execute_task(&sub, 0));
        }
        if (i == n - 1)
            last_pid = pid;
    }

    // Le père ferme tous les tubes
    for (int i = 0; i < 2 * (n - 1); i++)
        close(pipefds[i]);

    // Le père doit attendre tous les fils
    int status, last_exit_code = 0;
    for (int i = 0; i < n; i++)
    {
        int wstatus;
        pid_t wpid = wait(&wstatus);
        if (wpid == last_pid && WIFEXITED(wstatus))
        {
            last_exit_code = WEXITSTATUS(wstatus); // Le code de retour global est celui du dernier
        }
    }
    return last_exit_code;
}

/*
 Fonction  qui execute des taches (Sequence ou Simple)
 Si is_root = 1 alors ca vide les logs au début, et écrit dans times-exitcodes à la fin.
 Si is_root = 0 on appel recursivement la fonction sans toucher aux fichier logs
 */
int execute_task(task_t *task, int is_root)
{
    //  Si c'est la tâche racine, on vide les fichiers stdout et stderr pour pas se retrouver avec dans stdout la sortie standars dupliqué si la tache est executé plusieurs fois
    if (is_root)
    {
        Viderlogs(task);
    }

    int last_exit = 0;
    uint16_t type = task->task_command.TYPE;

    // Si c'est une tache simple
    if (type == TYPE_SI)
    {
        last_exit = execute_simple_task(task, &task->task_command.content.ARGS); // si c'est une tache simple on appelle directement la fonction execute_simple_task qui execute des tache simple
    }
    // si c'est une séquence de tache
    else if (type == TYPE_SQ)
    {
        complex_command *seq = &task->task_command.content.CMD;

        for (uint32_t i = 0; i < seq->NBCMDS; i++)
        {                                    // on cree une sous tache pour chaque commande dans la séquence ce qui va permettre de les utiliser comme des taches (va permettre de gerer le cas ou une séquence contient une séquence)
            task_t temp = *task;             // on copie la tache parent qui contient toute les infos
            temp.task_command = seq->CMD[i]; // puis on remplace la commande de la tache parent par la i-eme tache de la séquence

            // Appel récursif avec is_root = 0
            // (Pour ne pas effacer stdout/stderr et ne pas logger chaque étape)
            last_exit = execute_task(&temp, 0); // et on l'execute en appelant recursivement la fonction avec is_root = 0 , on va donc executer chaque tache de la séquence sans vider a chaque fois et on enregistre le dernier code de retour

            if (last_exit == -1)
                break;
        }
    }
    // Cas Pipeline (Ticket 22)
    else if (type == TYPE_PL)
    {
        last_exit = execute_pipeline(task, &task->task_command.content.CMD);
    }
    // Cas Conditionnelle (Ticket 23)
    else if (type == TYPE_IF)
    {
        // 1. On prépare une copie de la tâche pour exécuter la CONDITION
        task_t temp = *task;

        // Attention : condition est un pointeur, on doit déréférencer (*) pour avoir la structure command
        temp.task_command = *task->task_command.content.IF.condition;

        // On exécute la condition (is_root = 0 pour ne pas écraser les logs maintenant)
        int cond_res = execute_task(&temp, 0);

        // Si erreur interne (fork/pipe failed), on arrête
        if (cond_res == -1)
            return -1;

        if (cond_res == 0)
        {
            // SUCCÈS (0) : On exécute la branche THEN
            temp.task_command = *task->task_command.content.IF.then_branch;
            last_exit = execute_task(&temp, 0);
        }
        else
        {
            // ÉCHEC (!= 0) : On regarde si une branche ELSE existe
            if (task->task_command.content.IF.else_branch != NULL)
            {
                temp.task_command = *task->task_command.content.IF.else_branch;
                last_exit = execute_task(&temp, 0);
            }
            else
            {
                // Pas de branche ELSE et condition fausse.
                // Convention Shell : si le if échoue et pas de else, le code de retour global est 0 (succès).
                last_exit = 0;
            }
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

    // Si c'est la tâche racine, on ecrit ensuit le dernier code de retour dans times-exitcodes ainsi que l'heure a laquelle la tache a finit de s'executer
    if (is_root)
    {
        char log_path[MAX];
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