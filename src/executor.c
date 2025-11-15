#include "executor.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <string.h>
#include <errno.h>


//convertisseur pour execvp (execvp(const char *file, char *const argv[])) (string en char)
static char **args_to_argv(arguments *args) {
    if (args->ARGC == 0){
        return NULL;
    }
    char **tmp = malloc((args->ARGC + 1) * sizeof(char *));
    if (tmp==NULL){ 
        return NULL;
    }
    for (uint32_t i = 0; i < args->ARGC; i++){
        tmp[i] = (char *)args->ARGV[i].DATA;
    }
    tmp[args->ARGC] = NULL;
    return tmp;
}