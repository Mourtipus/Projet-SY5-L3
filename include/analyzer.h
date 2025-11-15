#ifndef TASK_PARSER_H
#define TASK_PARSER_H

#include "erraid.h"

int load_all_tasks(erraid_daemon_t *daemon);
int parse_command_directory(const char *cmd_dir_path, command *out_command);

#endif