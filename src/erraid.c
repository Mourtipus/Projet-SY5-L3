#include "erraid.h"
#include "calendar.h"   
#include <stdio.h>       
#include <stdlib.h>      
#include <unistd.h>     
#include <time.h>        


void run_d(erraid_daemon_t *daemon) {
    daemon->is_running = 1;
    while (daemon->is_running) {
        for (uint32_t i = 0; i < daemon->nbtasks; i++) {
            task_t *current_task = daemon->tasks[i];
            if (correct_time(&current_task->task_timing)) {
                //on mettra ici les trucs pour lancer ce qu'on veut faire

            }
        }
        sleep(60);
        
    }
}

int main(int argc, char *argv[]) {
    erraid_daemon_t *daemon = calloc(1, sizeof(erraid_daemon_t));
    if (daemon == NULL) {
        perror("calloc");
        return 1;
    }
    run_d(daemon);
    free(daemon);
    return 0;
}