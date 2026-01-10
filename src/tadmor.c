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
    uint64_t all_ones = 0;
    for (int i = 0; i < range; i++)
        all_ones |= (1ULL << i);

    // cas "*"
    if ((val & all_ones) == all_ones)
    {
        printf("* ");
        return;
    }

    int first = 1;

    for (int i = 0; i < range;)
    {
        // sauter les bits à 0
        if (!(val & (1ULL << i)))
        {
            i++;
            continue;
        }

        int start = i;
        int end = i;

        // agrandir la plage tant que les bits suivants sont à 1
        while (end + 1 < range && (val & (1ULL << (end + 1))))
        {
            end++;
        }

        if (!first)
            printf(",");

        if (start == end)
        {
            printf("%d", start);
        }
        else
        {
            printf("%d-%d", start, end);
        }

        first = 0;
        i = end + 1;
    }

    // aucun bit à 1 → "-"
    if (first)
        printf("-");

    printf(" ");
}

// Fonction récursive pour lire l'arbre de commande

int print_command_tree(int fd, int is_root)
{
    uint16_t type;
    if (read_uint16_be(fd, &type) != 0)
        return 0;


    if (type == 0x5351 || type == 0x504C)
    {
        uint32_t nb_children;
        read_uint32_be(fd, &nb_children);

        if (!is_root) printf("( ");

        char sep = (type == 0x5351) ? ';' : '|';

        for (uint32_t i = 0; i < nb_children; i++)
        {
            print_command_tree(fd, 0);
            if (i < nb_children - 1)
                printf(" %c ", sep);
        }

        if (!is_root) printf(" )");
        return 0;
    }
    
    else if (type == 0x4946)
    {
        if (!is_root) printf("( ");
        printf("if ");
        
       
        int simple = print_command_tree(fd, 0);
        if (simple) printf(" ; "); else printf(" ");
        
       
        printf("then ");
        simple = print_command_tree(fd, 0);
        uint8_t has_else;
        read_uint8_be(fd, &has_else);
        if (has_else) {
            if (simple) printf(" ; "); else printf(" ");
            printf("else ");
            simple = print_command_tree(fd, 0);
        }
        
        if (simple) printf(" ; "); else printf(" ");
        printf("fi");
        
        if (!is_root) printf(" )");
        return 0;
    }
    else if (type == 0x5349)
    {
        uint32_t nb_args;
        read_uint32_be(fd, &nb_args);

        for (uint32_t i = 0; i < nb_args; i++)
        {
            string arg;
            if (read_string(fd, &arg) == 0)
            {
                printf("%s", (char *)arg.DATA);
                if (i < nb_args - 1)
                    printf(" ");
                free(arg.DATA);
            }
        }
        return 1;
    }
    return 0;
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
        // Note: on enlève 'string cmd_line;' car on ne lit plus une simple string

        if (read_uint64_be(fd, &id) != 0)
            break;
        if (read_timing(fd, &t) != 0)
            break;

        // 1. Affichage ID
        printf("%lu: ", (unsigned long)id);

        // 2. Affichage Cron
        print_bitmask(t.MINUTES, 60);
        print_bitmask(t.HOURS, 24);
        print_bitmask(t.DAYSOFWEEK, 7);

        // 3. Affichage Arbre de commande (Correction ici)
        print_command_tree(fd, 1);

        printf("\n");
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
    int create_mode = 0;
    int no_timing = 0;

    int combine_mode = 0;
    uint16_t type_comb = 0;
    uint32_t nb_ids = 0;
    uint64_t *ids_to_combine = NULL;

    char *user = getenv("USER");
    if (!user) user = "unknown";
    snprintf(client.pipes_dir, sizeof(client.pipes_dir), DEFAULT_PIPES_DIR, user);

    while ((opt = getopt(argc, argv, "P:lqo:e:x:r:cns:p:i:")) != -1) {
        switch (opt) {
            case 'P':
                strncpy(client.pipes_dir, optarg, sizeof(client.pipes_dir) - 1);
                client.pipes_dir[sizeof(client.pipes_dir) - 1] = '\0';
                break;

            case 'l': // LIST
                action_found = 1; opcode = OP_LIST; uses_id = 0;
                break;

            case 'q': // TERMINATE
                action_found = 1; opcode = OP_TERMINATE; uses_id = 0;
                break;

            case 'x': // TIMES_EXITCODES
                action_found = 1; opcode = OP_TIMES_EXITCODES;
                current_id = strtoull(optarg, NULL, 10); uses_id = 1;
                break;

            case 'o': // STDOUT
                action_found = 1; opcode = OP_STDOUT;
                current_id = strtoull(optarg, NULL, 10); uses_id = 1;
                break;

            case 'e': // STDERR
                action_found = 1; opcode = OP_STDERR;
                current_id = strtoull(optarg, NULL, 10); uses_id = 1;
                break;

            case 'c': // CREATE Simple
                action_found = 1; create_mode = 1; opcode = OP_CREATE;
                break;

            case 'n': // Tâche sans horaire
                no_timing = 1;
                break;

            case 'r': // REMOVE
                action_found = 1; opcode = OP_REMOVE;
                current_id = strtoull(optarg, NULL, 10); uses_id = 1;
                break;

            case 's': // COMBINE Séquence
                action_found = 1; combine_mode = 1; opcode = OP_COMBINE; type_comb = TYPE_SQ;
                break;

            case 'p': // COMBINE Pipeline
                action_found = 1; combine_mode = 1; opcode = OP_COMBINE; type_comb = TYPE_PL;
                break;

            case 'i': // COMBINE Conditionnelle
                action_found = 1; combine_mode = 1; opcode = OP_COMBINE; type_comb = TYPE_IF;
                break;

            default:
                fprintf(stderr, "Usage: %s [-l] [-q] [-x ID] [-o ID] [-e ID] [-r ID] [-c CMD] [-s IDs] [-p IDs] [-i IDs]\n", argv[0]);
                exit(EXIT_FAILURE);
        }
    }

    if (!action_found) {
        fprintf(stderr, "Erreur : aucune action spécifiée.\n");
        exit(EXIT_FAILURE);
    }

    if (connect_daemon(&client) != 0) exit(EXIT_FAILURE);

    if (create_mode) {
        if (optind >= argc) {
            fprintf(stderr, "Erreur : Commande manquante après -c\n");
            exit(EXIT_FAILURE);
        }

        timing t = {0, 0, 0};
        if (!no_timing) {
            t.MINUTES = ~0ULL; t.HOURS = ~0U; t.DAYSOFWEEK = ~0U;
        }

        command cmd;
        cmd.TYPE = TYPE_SI;
        cmd.content.ARGS.ARGC = argc - optind;
        cmd.content.ARGS.ARGV = malloc(cmd.content.ARGS.ARGC * sizeof(string));
        for (int i = 0; i < (int)cmd.content.ARGS.ARGC; i++) {
            cmd.content.ARGS.ARGV[i].LENGTH = strlen(argv[optind + i]);
            cmd.content.ARGS.ARGV[i].DATA = (uint8_t *)strdup(argv[optind + i]);
        }

        write_uint16_be(client.request_fd, OP_CREATE);
        write_timing(client.request_fd, &t);
        write_command_tree(client.request_fd, &cmd);

        uint16_t status;
        if (read_uint16_be(client.reply_fd, &status) == 0 && status == ANS_OK) {
            uint64_t new_id;
            read_uint64_be(client.reply_fd, &new_id);
            printf("Tâche créée avec l'ID : %lu\n", new_id);
        }
        for(int i=0; i<(int)cmd.content.ARGS.ARGC; i++) free(cmd.content.ARGS.ARGV[i].DATA);
        free(cmd.content.ARGS.ARGV);

    } else if (combine_mode) {

        nb_ids = 1 + (argc - optind);
        
        if (type_comb == TYPE_IF && (nb_ids < 2 || nb_ids > 3)) {
            fprintf(stderr, "Erreur : la combinaison conditionnelle (-i) nécessite 2 ou 3 IDs.\n");
            exit(EXIT_FAILURE);
        }

        ids_to_combine = malloc(nb_ids * sizeof(uint64_t));
        ids_to_combine[0] = strtoull(optarg, NULL, 10);
        for (uint32_t i = 1; i < nb_ids; i++) {
            ids_to_combine[i] = strtoull(argv[optind + i - 1], NULL, 10);
        }

        /* Envoi de la requête COMBINE */
        write_uint16_be(client.request_fd, OP_COMBINE);
        write_uint16_be(client.request_fd, type_comb);
        write_uint32_be(client.request_fd, nb_ids);
        for (uint32_t i = 0; i < nb_ids; i++) {
            write_uint64_be(client.request_fd, ids_to_combine[i]);
        }

        uint16_t status;
        if (read_uint16_be(client.reply_fd, &status) == 0 && status == ANS_OK) {
            uint64_t new_id;
            read_uint64_be(client.reply_fd, &new_id);
            printf("Nouvelle tâche combinée créée avec l'ID : %lu\n", new_id);
        } else {
            fprintf(stderr, "Erreur serveur lors de la combinaison.\n");
        }
        free(ids_to_combine);

    } else {
        if (send_request(&client, opcode, uses_id ? &current_id : NULL) != 0) {
            close(client.request_fd);
            close(client.reply_fd);
            exit(EXIT_FAILURE);
        }
    }

    close(client.request_fd);
    close(client.reply_fd);
    return 0;
}