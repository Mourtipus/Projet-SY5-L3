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
#define MAX 4096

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

    default:
        fprintf(stderr, "Opcode inconnu: 0x%04X\n", opcode);
        send_error_reply(rep_fd, 0); // Erreur générique
        break;
    }

    // --- ETAPE CRUCIALE 2 : FERMETURE DU TUBE DE REPONSE ---
    // C'est ce close() qui envoie le signal EOF au client/test python.
    // Sans lui, le test attend indéfiniment et time out.
    close(rep_fd);
}
