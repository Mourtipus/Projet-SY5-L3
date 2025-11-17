#ifndef ERRAID_H
#define ERRAID_H

#include "task.h"

typedef struct
{
	int is_running; /*c'est demandé qu'il tourne jusqu'à qu'on ait une demande explicite du contraire*/
	uint32_t nbtasks;
	task_t **tasks;				/*les 2 vont ensembles, on nous demande de maintenir des struct contenant toutes les infos nécessaires, donc un tableau de task_t*/
	uint64_t next_task_id;		/*à chaque fois qu'on fait une nouvelle task, on lui donne à ce champ l'id puis on l'incrémente, c'est genre un compteur*/
	char *dir_path;				/*le chemin de la racine de l'arborescence quand on fait l'option -r */
	char *pipes_dir_path;		/*pour l'option -p*/
	int erraid_request_pipe_fd; /*les 2 descripteurs des pipes de communication*/
	int erraid_reply_pipe_fd;
} erraid_daemon_t;

#endif
