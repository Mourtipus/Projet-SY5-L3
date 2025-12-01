#ifndef ERRAID_H
#define ERRAID_H

#include "task.h" 
#define MAX 2048

typedef struct
{
	int is_running;

	uint32_t nbtasks;
	task_t **tasks;

	uint64_t next_task_id;

	char dir_path[MAX];

	char pipes_dir_path[MAX];
	int erraid_request_pipe_fd;
	int erraid_reply_pipe_fd;

} erraid_daemon_t;

#endif