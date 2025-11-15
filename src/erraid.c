#include "erraid.h"
#include "calendar.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include "executor.h"

void run_d(erraid_daemon_t *daemon)
{
    daemon->is_running = 1;
    while (daemon->is_running)
    {
        time_t now = time(NULL);
        time_t current_minute = now / 60;
        for (uint32_t i = 0; i < daemon->nbtasks; i++)
        {
            task_t *current_task = daemon->tasks[i];
            if (current_task->last_run_minute == current_minute)
            { // on evite d'avoir deux tache a la meme minute
                continue;
            }
            if (current_task->task_command.TYPE == 0x5349)
            {
                if (correct_time(&current_task->task_timing))
                {
                    int code = execute_simple_task(current_task, &current_task->task_command.content.ARGS);
                    current_task->last_run_minute = current_minute;
                }
            }
        }
        sleep(60 - (time(NULL) % 60));
    }
}

int main(int argc, char *argv[])
{
    erraid_daemon_t *daemon = calloc(1, sizeof(erraid_daemon_t));
    if (daemon == NULL)
    {
        perror("calloc");
        return 1;
    }
    run_d(daemon);
    free(daemon);
    return 0;
}