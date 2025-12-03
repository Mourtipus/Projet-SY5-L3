#include "erraid_support.h"
#include "erraid.h"
#include "protocole.h"
#include "serialisation.h"
#include <stdio.h>
#include <unistd.h>
#include <errno.h>

static void send_simple_reply(int fd, uint16_t status) {
    if (write_uint16_be(fd, status) != 0) {
        perror("send_simple_reply");
    }
}


static void send_error_reply(int fd, uint16_t err_code) {
    write_uint16_be(fd, ANS_ERROR);
    write_uint16_be(fd, err_code);
}

void handle_client_request(erraid_daemon_t *daemon) {
    uint16_t opcode;
    int req_fd = daemon->erraid_request_pipe_fd;
    int rep_fd = daemon->erraid_reply_pipe_fd;
    if (read_uint16_be(req_fd, &opcode) != 0) {
        return;
    }

    printf("[Daemon] Requête reçue : 0x%04X\n", opcode);
    //LES PRINTS on pourra les enlever, c'est juste le temps de faire les tests
    switch (opcode) {
        case OP_LIST: // LIST -l
            printf("OP_LIST\n");
            send_simple_reply(rep_fd, ANS_OK);
            break;

        case OP_TERMINATE: // TERMINATE -q
            printf(" OP_TERMINATE\n");
            send_simple_reply(rep_fd, ANS_OK);
            daemon->is_running = 0; // Ceci arrêtera la boucle while dans erraid.c !
            break;

        case OP_TIMES_EXITCODES: // TIMES_EXITCODES -x
            // Note: Il faudrait lire l'ID (uint64) qui suit l'opcode
            printf("OP_TIMES_EXITCODES\n");
            send_error_reply(rep_fd, ERR_NF);
            break;

        case OP_STDOUT: // STDOUT -o
            printf("OP_STDOUT\n");
            send_error_reply(rep_fd, ERR_NF);
            break;

        case OP_STDERR: // STDERR -e
            printf("OP_STDERR\n");
            send_error_reply(rep_fd, ERR_NF);
            break;

        default:
            fprintf(stderr, "default 0x%04X\n", opcode);
            send_simple_reply(rep_fd, ANS_ERROR);
            break;
    }
}