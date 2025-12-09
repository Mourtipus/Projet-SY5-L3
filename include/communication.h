#ifndef COMMUNICATION_H
#define COMMUNICATION_H

#include "erraid.h"

int setup_pipes(erraid_daemon_t *daemon);// met en place les tubes

void cleanup_pipes(erraid_daemon_t *daemon);//ferme et nettoie les tubes 
int run_poll_loop(erraid_daemon_t *daemon, int timeout_ms);

#endif