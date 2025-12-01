#include "communication.h"
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>

int setup_pipes(erraid_daemon_t *daemon) {
    if (mkdir(daemon->pipes_dir_path, 0700) == -1 && errno != EEXIST) { // on regarde si le dossier pipes a été créer 
        perror("mkdir pipes");
        return -1;
    }


    if (mkdir(daemon->pipes_dir_path, S_IRWXU) == -1 && errno != EEXIST) { //on creer le dossier pipes , si il existe deja pas d'erreur aussi. (S_IRWXU pour lutilisateur seulement)
        perror("mkdir pipes directory");
        return -1;
    }

    char request_path[MAX];
    char reply_path[MAX];

    snprintf(request_path, sizeof(request_path), "%s/erraid-request-pipe", daemon->pipes_dir_path);
    snprintf(reply_path, sizeof(reply_path), "%s/erraid-reply-pipe", daemon->pipes_dir_path);

    unlink(request_path); //petite prévention ca se trouve les fichier existent, pour les recréer
    unlink(reply_path);

    if (mkfifo(request_path, S_IRUSR | S_IWUSR) != 0) { //creation tube nommées AKA fifo le goat
        perror("mkfifo request");
        return -1;
    }
    if (mkfifo(reply_path, S_IRUSR | S_IWUSR) != 0) { //meme chose pour reply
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