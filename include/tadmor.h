#ifndef TADMOR_H
#define TADMOR_H

#include <stdint.h>
#include "protocole.h"

#define MAX_PATH_LEN 2048


typedef struct {
    int request_fd;              
    int reply_fd;                 
    char pipes_dir[MAX_PATH_LEN];
} tadmor_client_t;

#endif