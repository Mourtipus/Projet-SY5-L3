#ifndef ERRAID_H
#define ERRAID_H

#include "task.h" // Nécessaire pour le type task_t

typedef struct
{
	/* État du démon */
	int is_running;

	/* Liste des tâches chargées en mémoire */
	uint32_t nbtasks;
	task_t **tasks;

	/* Identifiant pour la prochaine création de tâche (Jalon 2) */
	uint64_t next_task_id;

	/* * Chemin racine de l'arborescence.
	 * CRITIQUE : Doit être un tableau statique pour permettre
	 * l'utilisation de snprintf/strncpy sans malloc manuel dans le main.
	 */
	char dir_path[1024];

	/* Chemins et descripteurs pour les pipes (Jalon 2) */
	char *pipes_dir_path;
	int erraid_request_pipe_fd;
	int erraid_reply_pipe_fd;

} erraid_daemon_t;

#endif