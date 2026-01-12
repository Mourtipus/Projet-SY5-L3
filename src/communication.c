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

int setup_pipes(erraid_daemon_t *daemon)
{
    // on va s'assurer que le répertoire racine existe
    if (mkdir(daemon->dir_path, S_IRWXU) == -1 && errno != EEXIST)
    {
        perror("mkdir run directory");
        return -1;
    }

    char tasks_path[MAX];
    snprintf(tasks_path, sizeof(tasks_path), "%s/tasks", daemon->dir_path);
    if (mkdir(tasks_path, S_IRWXU) == -1 && errno != EEXIST)
    {
        perror("mkdir tasks directory");
        return -1;
    }

    // on créé le répertoire pipes/
    if (mkdir(daemon->pipes_dir_path, S_IRWXU) == -1 && errno != EEXIST)
    {
        perror("mkdir pipes directory");
        return -1;
    }

    char request_path[MAX];
    char reply_path[MAX];

    snprintf(request_path, sizeof(request_path), "%s/erraid-request-pipe", daemon->pipes_dir_path);
    snprintf(reply_path, sizeof(reply_path), "%s/erraid-reply-pipe", daemon->pipes_dir_path);

    unlink(request_path);
    unlink(reply_path);

    if (mkfifo(request_path, S_IRUSR | S_IWUSR) != 0)
    {
        perror("mkfifo request");
        return -1;
    }
    if (mkfifo(reply_path, S_IRUSR | S_IWUSR) != 0)
    {
        perror("mkfifo reply");
        return -1;
    }

    daemon->erraid_request_pipe_fd = open(request_path, O_RDONLY | O_NONBLOCK);
    if (daemon->erraid_request_pipe_fd == -1)
    {
        perror("open request pipe");
        return -1;
    }

    daemon->erraid_reply_pipe_fd = -1;

    return 0;
}

int run_poll_loop(erraid_daemon_t *daemon, int timeout_ms)
{
    struct pollfd fds[1];
    fds[0].fd = daemon->erraid_request_pipe_fd;
    fds[0].events = POLLIN;
    int ret = poll(fds, 1, timeout_ms);
    if (ret < 0)
    {
        if (errno == EINTR)
            return 0;
        perror("poll");
        return -1;
    }

    if (ret > 0)
    { // si on a une requête avant la fin du temps
        if (fds[0].revents & POLLIN)
        {
            handle_client_request(daemon);
            return 1;
        }
    }

    return 0;
}
