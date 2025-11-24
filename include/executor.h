#ifndef EXECUTOR_H
#define EXECUTOR_H

#include <stdint.h>
#include "task.h"

int execute_simple_task(task_t *task, arguments *args);

int execute_task(task_t *task, int is_root);

#endif
