#include "tadmor.h"
#include "serialisation.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>

#define DEFAULT_PIPES_DIR "/tmp/%s/erraid/pipes"

static int connect_daemon(tadmor_client_t *client)
{
    char request_path[MAX_PATH_LEN];
    char reply_path[MAX_PATH_LEN];
    snprintf(request_path, sizeof(request_path), "%s/erraid-request-pipe", client->pipes_dir);
    snprintf(reply_path, sizeof(reply_path), "%s/erraid-reply-pipe", client->pipes_dir);

    client->request_fd = open(request_path, O_WRONLY);
    if (client->request_fd == -1)
    {
        fprintf(stderr, "erreur open request%s\n", request_path);
        return -1;
    }

    client->reply_fd = open(reply_path, O_RDONLY);
    if (client->reply_fd == -1)
    {
        perror("open reply pipe");
        close(client->request_fd);
        return -1;
    }

    return 0;
}

void print_history(int fd)
{
    uint32_t nb_runs;
    if (read_uint32_be(fd, &nb_runs) != 0)
    {
        fprintf(stderr, "erreur read_uint32_be\n");
        return;
    }

    for (uint32_t i = 0; i < nb_runs; i++)
    {
        uint64_t time;
        uint16_t exit_code;

        if (read_uint64_be(fd, &time) != 0 || read_uint16_be(fd, &exit_code) != 0)
        {
            fprintf(stderr, "erreur read_uint64_be %d\n", i);
            return;
        }
        time_t t = (time_t)time;
        struct tm *tm_info = localtime(&t);
        char buffer[26];
        strftime(buffer, 26, "%Y-%m-%d %H:%M:%S", tm_info);

        printf("%s %d\n", buffer, exit_code);
    }
}
void print_bitmask(uint64_t val, int range)
{
    // si tous les bits sont à 1 (c'est-à-dire "*")
    uint64_t all_ones = 0;
    for (int i = 0; i < range; i++)
        all_ones |= (1ULL << i);

    //
    if ((val & all_ones) == all_ones)
    {
        printf("* ");
        return;
    }

    // Sinon, on liste les indices des bits à 1 (ex: "0,3,6")
    int count = 0;
    for (int i = 0; i < range; i++)
    {
        if ((val >> i) & 1)
        {
            if (count > 0)
                printf(",");
            printf("%d", i);
            count++;
        }
    }

    // Cas où rien n'est activé
    if (count == 0)
        printf("-");

    printf(" ");
}

void print_list(int fd)
{
    uint32_t nb_tasks;

    if (read_uint32_be(fd, &nb_tasks) != 0)
    {
        fprintf(stderr, "Erreur lecture nombre de tâches\n");
        return;
    }

    for (uint32_t i = 0; i < nb_tasks; i++)
    {
        uint64_t id;
        timing t;
        string cmd_line;

        if (read_uint64_be(fd, &id) != 0)
            break;
        if (read_timing(fd, &t) != 0)
            break;
        if (read_string(fd, &cmd_line) != 0)
            break;

        printf("%lu: ", (unsigned long)id);

        print_bitmask(t.MINUTES, 60);
        print_bitmask(t.HOURS, 24);
        print_bitmask(t.DAYSOFWEEK, 7);
        printf("%s\n", (char *)cmd_line.DATA);

        free(cmd_line.DATA);
    }
}

// fonction pour envoyer des requêtes (grâce aux write_uint)
int send_request(tadmor_client_t *client, uint16_t opcode, uint64_t *task_id)
{
    uint16_t status;
    uint16_t err_code;

    if (write_uint16_be(client->request_fd, opcode) != 0)
    {
        fprintf(stderr, "erreur lors de la récupération de l'opcode\n");
        return -1;
    }

    // si on a un task_id, on le récupère
    if (task_id != NULL)
    {
        if (write_uint64_be(client->request_fd, *task_id) != 0)
        {
            fprintf(stderr, "erreur lors de la récupération du task id\n");
            return -1;
        }
    }

    if (read_uint16_be(client->reply_fd, &status) != 0)
    {
        fprintf(stderr, "erreur read_uint16_be\n");
        return -1;
    }
    if (status == ANS_OK)
    {
        if (opcode == OP_TIMES_EXITCODES)
        {
            print_history(client->reply_fd);
        }
        else if (opcode == OP_LIST)
        {
            print_list(client->reply_fd);
        }
        else if (opcode == OP_STDOUT || opcode == OP_STDERR)
        {
            string s;
            if (read_string(client->reply_fd, &s) != 0)
            {
                fprintf(stderr, "erreur read_string \n");
                return -1;
            }
            if (s.LENGTH > 0)
            {
                fwrite(s.DATA, 1, s.LENGTH, stdout);
            }
            free(s.DATA);
        }
        else
        {
            printf("ok\n");
        }
        return 0;
    }
    else if (status == ANS_ERROR)
    { // erreur au niveau du serveur
        if (read_uint16_be(client->reply_fd, &err_code) != 0)
        {
            fprintf(stderr, "erreur read_uint16_be.\n");
            return -1;
        }
        if (err_code == ERR_NF)
        {
            fprintf(stderr, "erreur tache pas trouvée\n");
        }
        else if (err_code == ERR_NR)
        {
            fprintf(stderr, "erreur exécution)\n");
        }
        else
        {
            fprintf(stderr, "autre erreur 0x%04X\n", err_code);
        }
        return -1;
    }
    else
    { // erreur pas prévue
        fprintf(stderr, " erreur imprévue x%04X\n", status);
        return -1;
    }
}

int main(int argc, char *argv[])
{
    tadmor_client_t client;
    int opt;
    int action_found = 0;
    uint16_t opcode = 0;
    uint64_t current_id = 0;
    int uses_id = 0;
    char *user = getenv("USER");
    if (!user)
        user = "unknown";
    snprintf(client.pipes_dir, sizeof(client.pipes_dir), DEFAULT_PIPES_DIR, user);

    while ((opt = getopt(argc, argv, "p:lx:o:e:q")) != -1)
    {
        switch (opt)
        {
        case 'p': // les '-' avant les commandes, on traite les cas
            strncpy(client.pipes_dir, optarg, sizeof(client.pipes_dir) - 1);
            client.pipes_dir[sizeof(client.pipes_dir) - 1] = '\0';
            break;

        case 'l': // LIST
            action_found = 1;
            opcode = OP_LIST;
            uses_id = 0;
            break;

        case 'q': // TERMINATE
            action_found = 1;
            opcode = OP_TERMINATE;
            uses_id = 0;
            break;

        case 'x': // TIMES_EXITCODES
            action_found = 1;
            opcode = OP_TIMES_EXITCODES;
            current_id = strtoull(optarg, NULL, 10);
            uses_id = 1;
            break;

        case 'o': // STDOUT
            action_found = 1;
            opcode = OP_STDOUT;
            current_id = strtoull(optarg, NULL, 10);
            uses_id = 1;
            break;

        case 'e': // STDERR
            action_found = 1;
            opcode = OP_STDERR;
            current_id = strtoull(optarg, NULL, 10);
            uses_id = 1;
            break;

        default:
            fprintf(stderr, "utilisez %s -l, -q, -x, -o ou -e\n", argv[0]);
            exit(EXIT_FAILURE);
        }
    }

    if (!action_found)
    {
        // si on a mis une option invalide
        fprintf(stderr, "utilisez -l, -q, -x, -o ou -e\n");
        exit(EXIT_FAILURE);
    }
    if (connect_daemon(&client) != 0)
    {
        exit(EXIT_FAILURE);
    }

    if (send_request(&client, opcode, uses_id ? &current_id : NULL) != 0)
    {
        close(client.request_fd);
        close(client.reply_fd);
        exit(EXIT_FAILURE);
    }

    close(client.request_fd);
    close(client.reply_fd);

    return 0;
}