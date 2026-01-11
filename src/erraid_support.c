#include "erraid_support.h"
#include "erraid.h"
#include <string.h>
#include "protocole.h"
#include "serialisation.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>
#include <dirent.h>
#include <time.h>
#define MAX 4096

static int remove_recursive(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0)
        return -1;

    if (S_ISDIR(st.st_mode))
    {
        DIR *d = opendir(path);
        if (!d)
            return -1;

        struct dirent *de;
        while ((de = readdir(d)) != NULL)
        {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
                continue;

            char sub_path[MAX];
            snprintf(sub_path, MAX, "%s/%s", path, de->d_name);
            remove_recursive(sub_path); // Appel récursif pour les sous-dossiers (comme cmd/)
        }
        closedir(d);
        return rmdir(path);
    }
    else
    {
        return unlink(path); // Supprime un fichier (timing, stdout, etc.)
    }
}
static void send_simple_reply(int fd, uint16_t status)
{
    if (write_uint16_be(fd, status) != 0)
    {
        perror("send_simple_reply");
    }
}
static task_t *find_task_by_id(erraid_daemon_t *daemon, uint64_t id)
{
    for (uint32_t i = 0; i < daemon->nbtasks; i++)
    {
        if (daemon->tasks[i]->task_id == id)
        {
            return daemon->tasks[i];
        }
    }
    return NULL;
}

static void send_error_reply(int fd, uint16_t err_code)
{
    write_uint16_be(fd, ANS_ERROR);
    write_uint16_be(fd, err_code);
}

void handle_client_request(erraid_daemon_t *daemon)
{
    uint16_t opcode;

    int req_fd = daemon->erraid_request_pipe_fd;
    if (read_uint16_be(req_fd, &opcode) != 0)
    {
        return;
    }
    char reply_path[MAX];
    snprintf(reply_path, sizeof(reply_path), "%s/erraid-reply-pipe", daemon->pipes_dir_path);

    int rep_fd = open(reply_path, O_WRONLY);
    if (rep_fd == -1)
    {
        perror("open reply pipe dynamic");

        return;
    }

    printf("[Daemon] Requête reçue : 0x%04X\n", opcode);

    switch (opcode)
    {

    case OP_LIST:
    {
        printf("[Daemon] Traitement OP_LIST\n");

        send_simple_reply(rep_fd, ANS_OK);
        if (write_uint32_be(rep_fd, daemon->nbtasks) != 0)
            break;

        for (uint32_t i = 0; i < daemon->nbtasks; i++)
        {
            task_t *t = daemon->tasks[i];

            // ID et Timing
            if (write_uint64_be(rep_fd, t->task_id) != 0)
                break;
            if (write_timing(rep_fd, &t->task_timing) != 0)
                break;

            // Commande sous forme d'arbre binaire
            if (write_command_tree(rep_fd, &t->task_command) != 0)
            {
                perror("write_command_tree");
                break;
            }
        }
        break;
    }

    case OP_TIMES_EXITCODES: // Commande -x
    {
        uint64_t task_id;
        if (read_uint64_be(req_fd, &task_id) != 0)
            break;

        task_t *task = find_task_by_id(daemon, task_id);
        if (!task)
        {
            send_error_reply(rep_fd, ERR_NF);
            break;
        }

        char path[MAX];
        snprintf(path, sizeof(path), "%s/times-exitcodes", task->task_dir);

        int file_fd = open(path, O_RDONLY);
        if (file_fd < 0)
        {
            // Fichier inexistant = pas d'historique, mais requête valide
            send_simple_reply(rep_fd, ANS_OK);
            write_uint32_be(rep_fd, 0); // 0 entrées
            break;
        }

        struct stat st;
        if (fstat(file_fd, &st) < 0)
        {
            perror("fstat TIMES_EXITCODES");
            close(file_fd);
            send_error_reply(rep_fd, ERR_NR);
            break;
        }

        // Chaque entrée fait 10 octets (8 pour le temps + 2 pour le code)
        uint32_t nb_runs = st.st_size / 10;

        send_simple_reply(rep_fd, ANS_OK);
        if (write_uint32_be(rep_fd, nb_runs) != 0)
        {
            close(file_fd);
            break;
        }

        for (uint32_t i = 0; i < nb_runs; i++)
        {
            uint64_t time_val;
            uint16_t code_val;

            if (read_uint64_be(file_fd, &time_val) != 0 ||
                read_uint16_be(file_fd, &code_val) != 0)
            {
                break;
            }
            write_uint64_be(rep_fd, time_val);
            write_uint16_be(rep_fd, code_val);
        }

        close(file_fd);
        break;
    }

    case OP_STDOUT: // Commande -o
    case OP_STDERR: // Commande -e
    {
        uint64_t task_id;
        if (read_uint64_be(req_fd, &task_id) != 0)
            break;

        task_t *task = find_task_by_id(daemon, task_id);
        if (!task)
        {
            send_error_reply(rep_fd, ERR_NF);
            break;
        }

        char path[MAX];
        if (opcode == OP_STDOUT)
            snprintf(path, sizeof(path), "%s/stdout", task->task_dir);
        else
            snprintf(path, sizeof(path), "%s/stderr", task->task_dir);

        int fd = open(path, O_RDONLY);
        if (fd < 0)
        {
            // Si le fichier n'existe pas ou ne peut être ouvert
            send_error_reply(rep_fd, ERR_NR);
            break;
        }

        struct stat st;
        if (fstat(fd, &st) < 0)
        {
            close(fd);
            send_error_reply(rep_fd, ERR_NR);
            break;
        }

        string content;
        content.LENGTH = st.st_size;
        // +1 pour le '\0' de sécurité, même si on ne l'envoie pas forcément
        content.DATA = malloc(content.LENGTH + 1);

        if (!content.DATA)
        {
            close(fd);
            send_error_reply(rep_fd, ERR_NR);
            break;
        }

        ssize_t r = read(fd, content.DATA, content.LENGTH);
        close(fd);

        if (r != (ssize_t)content.LENGTH)
        {
            free(content.DATA);
            send_error_reply(rep_fd, ERR_NR);
            break;
        }

        // Envoi de la réponse
        send_simple_reply(rep_fd, ANS_OK);
        write_string(rep_fd, &content);

        free(content.DATA);
        break;
    }

    case OP_TERMINATE: // Commande -q
        // Il faut accuser réception avant de s'arrêter
        send_simple_reply(rep_fd, ANS_OK);
        daemon->is_running = 0; // Met fin à la boucle while dans erraid.c
        break;

    case OP_CREATE:
    {
        timing t;
        command cmd;

        // Lire depuis le tube
        if (read_timing(daemon->erraid_request_pipe_fd, &t) != 0)
            break;
        if (read_command_tree(daemon->erraid_request_pipe_fd, &cmd) != 0)
            break;

        // Créer le dossier de la tâche
        uint64_t id = daemon->next_task_id++;
        char task_dir[MAX];
        snprintf(task_dir, MAX, "%s/tasks/%lu", daemon->dir_path, id);
        mkdir(task_dir, 0700);

        // Sauvegarder le timing
        char path[MAX];
        snprintf(path, MAX, "%s/timing", task_dir);
        int fd_t = open(path, O_WRONLY | O_CREAT, 0600);
        write_timing(fd_t, &t);
        close(fd_t);

        // Sauvegarder la commande (Dossier cmd/)
        snprintf(path, MAX, "%s/cmd", task_dir);
        mkdir(path, 0700);

        char type_path[MAX], argv_path[MAX];
        snprintf(type_path, MAX, "%s/cmd/type", task_dir);
        snprintf(argv_path, MAX, "%s/cmd/argv", task_dir);

        int fd_type = open(type_path, O_WRONLY | O_CREAT, 0600);
        write_uint16_be(fd_type, cmd.TYPE);
        close(fd_type);

        if (cmd.TYPE == 0x5349)
        {
            int fd_argv = open(argv_path, O_WRONLY | O_CREAT, 0600);
            write_uint32_be(fd_argv, cmd.content.ARGS.ARGC);
            for (uint32_t i = 0; i < cmd.content.ARGS.ARGC; i++)
            {
                write_string(fd_argv, &cmd.content.ARGS.ARGV[i]);
            }
            close(fd_argv);
        }

        // Ajouter la tâche en mémoire vive (RAM)
        task_t *new_task = malloc(sizeof(task_t));
        new_task->task_id = id;
        new_task->task_timing = t;
        new_task->task_command = cmd; // On récupère la structure déjà lue
        snprintf(new_task->task_dir, sizeof(new_task->task_dir), "%s", task_dir);
        new_task->last_run_minute = time(NULL) / 60;

        // Agrandir le tableau des tâches
        daemon->tasks = realloc(daemon->tasks, sizeof(task_t *) * (daemon->nbtasks + 1));
        daemon->tasks[daemon->nbtasks] = new_task;
        daemon->nbtasks++;

        // Répondre au client (utilise rep_fd qui est déjà ouvert pour le bon pipe)
        send_simple_reply(rep_fd, ANS_OK);
        write_uint64_be(rep_fd, id);

        break;
    }

    case OP_REMOVE:
    {
        uint64_t id_to_del;
        if (read_uint64_be(req_fd, &id_to_del) != 0)
            break;

        int found_idx = -1;
        for (uint32_t i = 0; i < daemon->nbtasks; i++)
        {
            if (daemon->tasks[i]->task_id == id_to_del)
            {
                found_idx = i;
                break;
            }
        }

        if (found_idx == -1)
        {
            send_error_reply(rep_fd, ERR_NF); // task not found
            break;
        }

        if (remove_recursive(daemon->tasks[found_idx]->task_dir) != 0)
        {
            send_error_reply(rep_fd, ERR_NR);
            break;
        }

        task_t *t_to_del = daemon->tasks[found_idx];
        if (t_to_del->task_command.TYPE == 0x5349)
        { // Commande simple
            for (uint32_t i = 0; i < t_to_del->task_command.content.ARGS.ARGC; i++)
            {
                free(t_to_del->task_command.content.ARGS.ARGV[i].DATA);
            }
            free(t_to_del->task_command.content.ARGS.ARGV);
        }
        free(t_to_del); // On libère la structure une seule fois

        for (uint32_t i = found_idx; i < daemon->nbtasks - 1; i++)
        {
            daemon->tasks[i] = daemon->tasks[i + 1];
        }
        daemon->nbtasks--;

        if (daemon->nbtasks > 0)
        {
            daemon->tasks = realloc(daemon->tasks, sizeof(task_t *) * daemon->nbtasks);
        }
        else
        {
            free(daemon->tasks);
            daemon->tasks = NULL;
        }

        send_simple_reply(rep_fd, ANS_OK); // 0x4f4b
        break;
    }
    case OP_COMBINE:
    {
        uint16_t type_comb;
        uint32_t count;
        if (read_uint16_be(req_fd, &type_comb) != 0)
            break;
        if (read_uint32_be(req_fd, &count) != 0)
            break;

        task_t **targets = malloc(count * sizeof(task_t *));
        int all_exist = 1;
        for (uint32_t i = 0; i < count; i++)
        {
            uint64_t id;
            read_uint64_be(req_fd, &id);
            targets[i] = find_task_by_id(daemon, id);
            if (!targets[i])
                all_exist = 0;
        }

        if (!all_exist)
        {
            send_error_reply(rep_fd, ERR_NF);
            free(targets);
            break;
        }

        uint64_t new_id = daemon->next_task_id++;
        char new_task_path[MAX], new_cmd_path[MAX];
        snprintf(new_task_path, MAX, "%s/tasks/%lu", daemon->dir_path, new_id);
        snprintf(new_cmd_path, MAX, "%s/cmd", new_task_path);
        mkdir(new_task_path, 0700);
        mkdir(new_cmd_path, 0700);

        for (uint32_t i = 0; i < count; i++)
        {
            char old_cmd_dir[MAX], dest_sub_cmd[MAX];
            snprintf(old_cmd_dir, MAX, "%s/cmd", targets[i]->task_dir);
            snprintf(dest_sub_cmd, MAX, "%s/%u", new_cmd_path, i);

            if (rename(old_cmd_dir, dest_sub_cmd) != 0)
            {
                perror("rename combine");
            }

            remove_recursive(targets[i]->task_dir); //
        }

        char type_file[MAX];
        snprintf(type_file, MAX, "%s/type", new_cmd_path);
        int fd_type = open(type_file, O_WRONLY | O_CREAT, 0600);
        write_uint16_be(fd_type, type_comb); //
        close(fd_type);

        char timing_file[MAX];
        snprintf(timing_file, MAX, "%s/timing", new_task_path);
        timing default_t;
        default_t.MINUTES = ~0ULL;
        default_t.HOURS = ~0U;
        default_t.DAYSOFWEEK = ~0U;
        int fd_time = open(timing_file, O_WRONLY | O_CREAT, 0600);
        write_timing(fd_time, &default_t); //
        close(fd_time);

        load_all_tasks(daemon);
        task_t *t_new = find_task_by_id(daemon, new_id);
        if (t_new)
        {
            t_new->last_run_minute = time(NULL) / 60;
        }
        free(targets);
        send_simple_reply(rep_fd, ANS_OK);
        write_uint64_be(rep_fd, new_id);
        break;
    }

    default:
        fprintf(stderr, "Opcode inconnu: 0x%04X\n", opcode);
        send_error_reply(rep_fd, 0);
        break;
    }
    close(rep_fd);
}
