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
    int rep_fd = daemon->erraid_reply_pipe_fd;

    if (read_uint16_be(req_fd, &opcode) != 0)
    {
        return;
    }

    printf("[Daemon] Requête reçue : 0x%04X\n", opcode);
    // LES PRINTS on pourra les enlever, c'est juste le temps de faire les tests
    switch (opcode)
    {
    case OP_LIST: // LIST -l
        printf("[Daemon] Traitement OP_LIST\n");

        // 1. Envoyer le type de réponse (OK)
        send_simple_reply(rep_fd, ANS_OK);

        // 2. Envoyer le nombre total de tâches
        if (write_uint32_be(rep_fd, daemon->nbtasks) != 0)
        {
            perror("write nbtasks");
            break;
        }

        // 3. Boucler sur chaque tâche pour envoyer ses détails
        for (uint32_t i = 0; i < daemon->nbtasks; i++)
        {
            task_t *t = daemon->tasks[i];

            // A. Envoyer l'ID
            if (write_uint64_be(rep_fd, t->task_id) != 0)
                break;

            // B. Envoyer le Timing (Minutes, Heures, Jours)
            if (write_timing(rep_fd, &t->task_timing) != 0)
                break;

            // C. Envoyer la Commande (sous forme de texte)
            char *cmd_str = get_command_string(&t->task_command);
            if (cmd_str)
            {
                string s;
                s.LENGTH = (uint32_t)strlen(cmd_str);
                s.DATA = (uint8_t *)cmd_str;

                if (write_string(rep_fd, &s) != 0)
                    perror("write_string");

                free(cmd_str);
            }
            else
            {
                // Fallback si erreur d'allocation
                string err_s;
                err_s.LENGTH = 5;
                err_s.DATA = (uint8_t *)"ERROR";
                write_string(rep_fd, &err_s);
            }
        }
        break;

    case OP_TIMES_EXITCODES:
    {
        printf("OP_TIMES_EXITCODES\n");
        uint64_t task_id;
        if (read_uint64_be(req_fd, &task_id) != 0)
        { // on récupère et vérifie que l'id est bonne
            return;
        }
        task_t *task = find_task_by_id(daemon, task_id); // on cherche la tâche lié à l'id
        if (!task)
        {
            send_error_reply(rep_fd, ERR_NF);
            break;
        }
        char path[2048];
        snprintf(path, sizeof(path), "%s/times-exitcodes", task->task_dir);
        int file_fd = open(path, O_RDONLY);
        if (file_fd < 0)
        {
            send_simple_reply(rep_fd, ANS_OK);
            write_uint32_be(rep_fd, 0); // 0 entrées
            break;
        }
        struct stat st;
        if (fstat(file_fd, &st) < 0)
        {
            perror("fstat TIMES_EXITCODES");
            close(file_fd);
            send_error_reply(rep_fd, ERR_NR); // on envoie au client
            break;
        }

        uint32_t nb_runs = st.st_size / 10;

        // envoie de  la réponse + nombre d'entrées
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
            write_uint64_be(rep_fd, time_val); // envoie les octets de la date
            write_uint16_be(rep_fd, code_val); // ici ceux du code de retour
        }

        close(file_fd);
        break;
    }

    case OP_STDOUT:
    case OP_STDERR:
        {
        uint64_t task_id;

        if (read_uint64_be(req_fd, &task_id) != 0)//on lit l'id
            return;

        task_t *task = find_task_by_id(daemon, task_id);//on cherche la tache
        if (!task)
        {
            send_error_reply(rep_fd, ERR_NF);
            break;
        }

        char path[2048];
        if (opcode == OP_STDOUT) // on fait le chemin
            snprintf(path, sizeof(path), "%s/stdout", task->task_dir);
        else
            snprintf(path, sizeof(path), "%s/stderr", task->task_dir);

        int fd = open(path, O_RDONLY);
        if (fd < 0)
        {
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

        content.DATA[content.LENGTH] = '\0';

        send_simple_reply(rep_fd, ANS_OK);
        write_string(rep_fd, &content);

        free(content.DATA);
        break;
    }

    default:
        fprintf(stderr, "default 0x%04X\n", opcode);
        send_simple_reply(rep_fd, ANS_ERROR);
        break;
    }
}
