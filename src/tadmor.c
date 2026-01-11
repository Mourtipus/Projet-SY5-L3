#include "tadmor.h"
#include "serialisation.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>
#include <time.h>

#define DEFAULT_PIPES_DIR "/tmp/%s/erraid/pipes"

// --- Helper pour ouvrir le tube de réponse au bon moment ---
static int open_reply_pipe(tadmor_client_t *client)
{
    char reply_path[MAX_PATH_LEN];
    snprintf(reply_path, sizeof(reply_path), "%s/erraid-reply-pipe", client->pipes_dir);

    // On ouvre en lecture (bloquant), mais le démon aura déjà ouvert en écriture
    // car on appelle cette fonction APRES avoir envoyé la requête.
    client->reply_fd = open(reply_path, O_RDONLY);
    if (client->reply_fd == -1)
    {
        perror("open reply pipe");
        return -1;
    }
    return 0;
}

static int connect_daemon(tadmor_client_t *client)
{
    char request_path[MAX_PATH_LEN];
    snprintf(request_path, sizeof(request_path), "%s/erraid-request-pipe", client->pipes_dir);

    // On ouvre SEULEMENT le tube de requête ici
    client->request_fd = open(request_path, O_WRONLY);
    if (client->request_fd == -1)
    {
        fprintf(stderr, "Erreur connexion au démon (le démon est-il lancé ?)\n");
        return -1;
    }
    // On n'ouvre PAS encore le reply_fd ici pour éviter le blocage
    return 0;
}

// ... (Gardez print_history, print_bitmask inchangés) ...
void print_history(int fd)
{
    uint32_t nb_runs;
    if (read_uint32_be(fd, &nb_runs) != 0)
        return;

    for (uint32_t i = 0; i < nb_runs; i++)
    {
        uint64_t time;
        uint16_t exit_code;
        if (read_uint64_be(fd, &time) != 0 || read_uint16_be(fd, &exit_code) != 0)
            return;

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

    if ((val & all_ones) == all_ones)
    {
        printf("* ");
        return;
    }

    int first = 1;
    for (int i = 0; i < range;)
    {
        if (!(val & (1ULL << i)))
        {
            i++;
            continue;
        }
        int start = i, end = i;
        while (end + 1 < range && (val & (1ULL << (end + 1))))
            end++;
        if (!first)
            printf(",");
        if (start == end)
            printf("%d", start);
        else
            printf("%d-%d", start, end);
        first = 0;
        i = end + 1;
    }
    if (first)
        printf("-");
    printf(" ");
}

int print_command_tree(int fd, int is_root)
{
    uint16_t type;
    if (read_uint16_be(fd, &type) != 0)
        return 0;

    if (type == 0x5349)
    { // SI (Tâche simple)
        // Pas de parenthèses pour une commande simple (ex: echo coucou)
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
    else if (type == 0x5351 || type == 0x504C)
    { // SQ (Séquence) ou PL (Pipeline)
        uint32_t nb_children;
        read_uint32_be(fd, &nb_children);

        // CORRECTION : On affiche TOUJOURS les parenthèses pour les groupes
        printf("( ");

        char sep = (type == 0x5351) ? ';' : '|';
        for (uint32_t i = 0; i < nb_children; i++)
        {
            print_command_tree(fd, 0); // Les enfants ne sont pas racines
            if (i < nb_children - 1)
                printf(" %c ", sep);
        }

        printf(" )");
        return 0;
    }
    else if (type == 0x4946)
    { // IF

        // CORRECTION : On affiche TOUJOURS les parenthèses pour le IF
        printf("( ");

        printf("if ");
        int simple_cond = print_command_tree(fd, 0);
        if (simple_cond)
            printf(" ; ");
        else
            printf(" ");
        printf("then ");
        int simple_then = print_command_tree(fd, 0);
        uint8_t has_else;
        read_uint8_be(fd, &has_else);
        if (has_else)
        {
            if (simple_then)
                printf(" ; ");
            else
                printf(" ");
            printf("else ");
            int simple_else = print_command_tree(fd, 0);
            if (simple_else)
                printf(" ; ");
            else
                printf(" ");
        }
        else
        {
            if (simple_then)
                printf(" ; ");
            else
                printf(" ");
        }
        printf("fi");

        printf(" )");
        return 0;
    }
    return 0;
}

void print_list(int fd)
{
    uint32_t nb_tasks;
    if (read_uint32_be(fd, &nb_tasks) != 0)
    {
        fprintf(stderr, "Erreur lecture\n");
        return;
    }

    for (uint32_t i = 0; i < nb_tasks; i++)
    {
        uint64_t id;
        timing t;
        if (read_uint64_be(fd, &id) != 0)
            break;
        if (read_timing(fd, &t) != 0)
            break;

        printf("%lu: ", (unsigned long)id);
        if (t.MINUTES == 0 && t.HOURS == 0 && t.DAYSOFWEEK == 0)
            printf("- - - ");
        else
        {
            print_bitmask(t.MINUTES, 60);
            print_bitmask(t.HOURS, 24);
            print_bitmask(t.DAYSOFWEEK, 7);
        }
        print_command_tree(fd, 1);
        printf("\n");
    }
}

// Fonction modifiée pour ouvrir le pipe APRES l'envoi
int send_request(tadmor_client_t *client, uint16_t opcode, uint64_t *task_id)
{
    uint16_t status;
    uint16_t err_code;

    // 1. D'ABORD on écrit (cela débloque le poll du démon)
    if (write_uint16_be(client->request_fd, opcode) != 0)
        return -1;
    if (task_id != NULL)
    {
        if (write_uint64_be(client->request_fd, *task_id) != 0)
            return -1;
    }

    // 2. ENSUITE on ouvre le pipe de réponse (le démon l'a ouvert de son côté)
    if (open_reply_pipe(client) != 0)
        return -1;

    // 3. On lit la réponse
    if (read_uint16_be(client->reply_fd, &status) != 0)
    {
        close(client->reply_fd);
        return -1;
    }

    if (status == ANS_OK)
    {
        if (opcode == OP_TIMES_EXITCODES)
            print_history(client->reply_fd);
        else if (opcode == OP_LIST)
            print_list(client->reply_fd);
        else if (opcode == OP_STDOUT || opcode == OP_STDERR)
        {
            string s;
            if (read_string(client->reply_fd, &s) == 0)
            {
                if (s.LENGTH > 0)
                    fwrite(s.DATA, 1, s.LENGTH, stdout);
                free(s.DATA);
            }
        }
        else
            printf("ok\n");
    }
    else if (status == ANS_ERROR)
    {
        read_uint16_be(client->reply_fd, &err_code);
        if (err_code == ERR_NF)
            fprintf(stderr, "Erreur: tâche introuvable\n");
        else if (err_code == ERR_NR)
            fprintf(stderr, "Erreur: exécution/fichier\n");
        else
            fprintf(stderr, "Erreur serveur 0x%04X\n", err_code);

        close(client->reply_fd);
        return 1;
    }

    close(client->reply_fd);
    return 0;
}
uint64_t parse_range_to_mask(char *str, int max_range)
{ // transforme une chaine en bits uint64_t
    uint64_t mask = 0;
    char *copy = strdup(str);
    char *token = strtok(copy, ",");
    while (token)
    {
        if (strchr(token, '-'))
        {
            int start, end;
            if (sscanf(token, "%d-%d", &start, &end) == 2)
            {
                for (int i = start; i <= end && i < max_range; i++)
                    mask |= (1ULL << i);
            }
        }
        else
        {
            int val = atoi(token);
            if (val >= 0 && val < max_range)
                mask |= (1ULL << val);
        }
        token = strtok(NULL, ",");
    }
    free(copy);
    return mask;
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
    char *hour_arg = NULL;
    char *day_arg = NULL;
    char *min_arg = NULL;

    // PLUS BESOIN DE saved_optarg !

    char *user = getenv("USER");
    if (!user)
        user = "unknown";
    snprintf(client.pipes_dir, sizeof(client.pipes_dir), DEFAULT_PIPES_DIR, user);

    // Getopt : pas de deux-points apres s, p, i
    while ((opt = getopt(argc, argv, "P:lqo:e:x:r:cnspim:d:H:")) != -1)
    {
        switch (opt)
        {
        case 'P':
            strncpy(client.pipes_dir, optarg, sizeof(client.pipes_dir) - 1);
            client.pipes_dir[sizeof(client.pipes_dir) - 1] = '\0';
            break;
        case 'l':
            action_found = 1;
            opcode = OP_LIST;
            uses_id = 0;
            break;
        case 'q':
            action_found = 1;
            opcode = OP_TERMINATE;
            uses_id = 0;
            break;
        case 'x':
            action_found = 1;
            opcode = OP_TIMES_EXITCODES;
            current_id = strtoull(optarg, NULL, 10);
            uses_id = 1;
            break;
        case 'o':
            action_found = 1;
            opcode = OP_STDOUT;
            current_id = strtoull(optarg, NULL, 10);
            uses_id = 1;
            break;
        case 'e':
            action_found = 1;
            opcode = OP_STDERR;
            current_id = strtoull(optarg, NULL, 10);
            uses_id = 1;
            break;
        case 'c':
            action_found = 1;
            create_mode = 1;
            opcode = OP_CREATE;
            break;
        case 'n':
            no_timing = 1;
            break;
        case 'r':
            action_found = 1;
            opcode = OP_REMOVE;
            current_id = strtoull(optarg, NULL, 10);
            uses_id = 1;
            break;

        // Ici, on active juste le mode, on ne lit rien
        case 's':
            action_found = 1;
            combine_mode = 1;
            opcode = OP_COMBINE;
            type_comb = TYPE_SQ;
            break;
        case 'p':
            action_found = 1;
            combine_mode = 1;
            opcode = OP_COMBINE;
            type_comb = TYPE_PL;
            break;
        case 'i':
            action_found = 1;
            combine_mode = 1;
            opcode = OP_COMBINE;
            type_comb = TYPE_IF;
            break;

        case 'm':
            min_arg = optarg;
            break;
        case 'H':
            hour_arg = optarg;
            break;
        case 'd':
            day_arg = optarg;
            break;

        default:
            fprintf(stderr, "Usage incorrect\n");
            exit(EXIT_FAILURE);
        }
    }

    if (!action_found)
    {
        fprintf(stderr, "Erreur : aucune action.\n");
        exit(EXIT_FAILURE);
    }
    if (connect_daemon(&client) != 0)
        exit(EXIT_FAILURE);

    if (create_mode)
    {
        // ... (Ce bloc reste identique à ton code) ...
        if (optind >= argc)
        {
            fprintf(stderr, "Commande manquante\n");
            exit(EXIT_FAILURE);
        }
        timing t = {0, 0, 0};
        if (!no_timing)
        {
            t.MINUTES = ~0ULL;
            t.HOURS = ~0U;
            t.DAYSOFWEEK = ~0U;
            if (min_arg)
                t.MINUTES = parse_range_to_mask(min_arg, 60);
            if (hour_arg)
                t.HOURS = (uint32_t)parse_range_to_mask(hour_arg, 24);
            if (day_arg)
                t.DAYSOFWEEK = (uint8_t)parse_range_to_mask(day_arg, 7);
        }

        command cmd;
        cmd.TYPE = TYPE_SI;
        cmd.content.ARGS.ARGC = argc - optind;
        cmd.content.ARGS.ARGV = malloc(cmd.content.ARGS.ARGC * sizeof(string));
        for (int i = 0; i < (int)cmd.content.ARGS.ARGC; i++)
        {
            cmd.content.ARGS.ARGV[i].LENGTH = strlen(argv[optind + i]);
            cmd.content.ARGS.ARGV[i].DATA = (uint8_t *)strdup(argv[optind + i]);
        }
        write_uint16_be(client.request_fd, OP_CREATE);
        write_timing(client.request_fd, &t);
        write_command_tree(client.request_fd, &cmd);
        if (open_reply_pipe(&client) == 0)
        {
            uint16_t status;
            if (read_uint16_be(client.reply_fd, &status) == 0)
            {
                if (status == ANS_OK)
                {
                    uint64_t new_id;
                    read_uint64_be(client.reply_fd, &new_id);
                    printf("%lu\n", new_id);
                }
                else
                {
                    uint16_t err;
                    read_uint16_be(client.reply_fd, &err);
                    fprintf(stderr, "Erreur create 0x%X\n", err);
                    close(client.reply_fd);
                    exit(EXIT_FAILURE);
                }
            }
            close(client.reply_fd);
        }
        for (int i = 0; i < (int)cmd.content.ARGS.ARGC; i++)
            free(cmd.content.ARGS.ARGV[i].DATA);
        free(cmd.content.ARGS.ARGV);
    }
    else if (combine_mode)
    {
        nb_ids = argc - optind;

        if (type_comb == TYPE_IF && (nb_ids < 2 || nb_ids > 3))
        {
            fprintf(stderr, "Erreur IF args\n");
            exit(EXIT_FAILURE);
        }
        if (nb_ids < 2)
        {
            fprintf(stderr, "Erreur: Il faut au moins 2 IDs\n");
            exit(EXIT_FAILURE);
        }

        timing t = {0, 0, 0};
        if (!no_timing)
        {
            t.MINUTES = ~0ULL;
            t.HOURS = ~0U;
            t.DAYSOFWEEK = ~0U;
            if (min_arg)
                t.MINUTES = parse_range_to_mask(min_arg, 60);
            if (hour_arg)
                t.HOURS = (uint32_t)parse_range_to_mask(hour_arg, 24);
            if (day_arg)
                t.DAYSOFWEEK = (uint8_t)parse_range_to_mask(day_arg, 7);
        }

        ids_to_combine = malloc(nb_ids * sizeof(uint64_t));

        // On boucle sur argv à partir de optind
        for (uint32_t i = 0; i < nb_ids; i++)
        {
            ids_to_combine[i] = strtoull(argv[optind + i], NULL, 10);
        }

        write_uint16_be(client.request_fd, OP_COMBINE);
        write_timing(client.request_fd, &t);
        write_uint16_be(client.request_fd, type_comb);
        write_uint32_be(client.request_fd, nb_ids);
        for (uint32_t i = 0; i < nb_ids; i++)
            write_uint64_be(client.request_fd, ids_to_combine[i]);

        if (open_reply_pipe(&client) == 0)
        {
            uint16_t status;
            if (read_uint16_be(client.reply_fd, &status) == 0)
            {
                if (status == ANS_OK)
                {
                    uint64_t new_id;
                    read_uint64_be(client.reply_fd, &new_id);
                    printf("%lu\n", new_id);
                }
                else
                {
                    uint16_t err;
                    read_uint16_be(client.reply_fd, &err);
                    fprintf(stderr, "Erreur combine 0x%X\n", err);
                    close(client.reply_fd);
                    free(ids_to_combine);
                    exit(EXIT_FAILURE);
                }
            }
            close(client.reply_fd);
        }
        free(ids_to_combine);
    }
    else
    {
        if (send_request(&client, opcode, uses_id ? &current_id : NULL) != 0)
        {
            close(client.request_fd);
            exit(EXIT_FAILURE);
        }
    }

    close(client.request_fd);
    return 0;
}