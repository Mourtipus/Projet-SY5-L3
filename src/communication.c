#include "communication.h"
#include "erraid_support.h"
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <errno.h>
#include <poll.h>
#include <string.h>

int setup_pipes(erraid_daemon_t *daemon) {
    if (mkdir(daemon->pipes_dir_path, 0666) == -1 && errno != EEXIST) { //on creer le dossier pipes , si il existe deja pas d'erreur aussi. (S_IRWXU pour lutilisateur seulement)
        perror("mkdir pipes directory");
        return -1;
    }

    char request_path[MAX];
    char reply_path[MAX];

    snprintf(request_path, sizeof(request_path), "%s/erraid-request-pipe", daemon->pipes_dir_path);
    snprintf(reply_path, sizeof(reply_path), "%s/erraid-reply-pipe", daemon->pipes_dir_path);

    unlink(request_path); //petite prévention ca se trouve les fichier existent, pour les recréer
    unlink(reply_path);

    if (mkfifo(request_path, 0666) != 0) { //creation tube nommées AKA fifo le goat
        perror("mkfifo request");
        return -1;
    }
    if (mkfifo(reply_path, 0666) != 0) { //meme chose pour reply
        perror("mkfifo reply");
        return -1;
    }


    
    //On ouvre les tubes
    daemon->erraid_request_pipe_fd = open(request_path, O_RDONLY | O_NONBLOCK);  //tube requete , en lecture pour lire les requetes, O_NONBLOCK pour pas ce bloquer si le tube est vide
    if (daemon->erraid_request_pipe_fd == -1) {
        perror("open request pipe");
        return -1;
    }

    daemon->erraid_reply_pipe_fd = open(reply_path, O_RDWR | O_NONBLOCK); //tube reponse, en ecriture pour ecrire les reponse et aussi en lecture aussi pour pas bloquer si le client est pas la
    if (daemon->erraid_reply_pipe_fd == -1) {
        perror("open reply pipe");
        close(daemon->erraid_request_pipe_fd);// on ferme le premier si le second échoue car il peut rester ouvert, il peut avoir des fuites
        return -1;
    }

    //printf("On a les tubes dans : %s\n", daemon->pipes_dir_path);
    return 0;
}

void cleanup_pipes(erraid_daemon_t *daemon) { // nettoie les pipes
    char request_path[MAX];
    char reply_path[MAX];

    snprintf(request_path, sizeof(request_path), "%s/erraid-request-pipe", daemon->pipes_dir_path);
    snprintf(reply_path, sizeof(reply_path), "%s/erraid-reply-pipe", daemon->pipes_dir_path);

    // on ferme les descripteur
    if (daemon->erraid_request_pipe_fd != -1) close(daemon->erraid_request_pipe_fd);
    if (daemon->erraid_reply_pipe_fd != -1) close(daemon->erraid_reply_pipe_fd);

    // on supprime les fichiers
    unlink(request_path);
    unlink(reply_path);
    
    //printf("Nettoyage terminé.\n");
}

int run_poll_loop(erraid_daemon_t *daemon, int timeout_ms) {
    struct pollfd fds[1];
    fds[0].fd = daemon->erraid_request_pipe_fd;
    fds[0].events = POLLIN; 
    int ret = poll(fds, 1, timeout_ms);
    if (ret < 0) {
        if (errno == EINTR) return 0;
        perror("poll");
        return -1;
    }

    if (ret > 0) { //si on a une requête avant la fin du temps
        if (fds[0].revents & POLLIN) {
            handle_client_request(daemon);
            return 1; 
        }
    }
    
    return 0;
}
