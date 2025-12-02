#ifndef PROTOCOL_H
#define PROTOCOL_H
#include <stdint.h>

// on écrit des constants qui définissent l'action que le client demande au démon d'effectuer.

#define OP_LIST ((uint16_t)0x4c53) // Demande la liste de toutes les tâches

#define OP_CREATE ((uint16_t)0x4352) // Demande la création d'une tâche simple

#define OP_COMBINE ((uint16_t)0x4342) // Demande la création d'une tâche complexe

#define OP_REMOVE ((uint16_t)0x524d) // Demande la suppression d'une tâche existante

#define OP_TIMES_EXITCODES ((uint16_t)0x5458) // Demande l'historique des exécutions (times et exit codes)

#define OP_STDOUT ((uint16_t)0x534f) // Demande le contenu de la sortie standard (stdout) de la dernière exécution

#define OP_STDERR ((uint16_t)0x5345) // Demande le contenu de la sortie erreur (stderr) de la dernière exécution

#define OP_TERMINATE ((uint16_t)0x4b49) // Demande l'arrêt complet du démon

// réponse du démon vers le client

#define ANS_OK ((uint16_t)0x4f4b)

#define ANS_ERROR ((uint16_t)0x4552)
// en  cas d'erreur, le détail
#define ERR_NF ((uint16_t)0x4e46)

/* 0x4e52 : 'N' 'R' -> Not Run */
#define ERR_NR ((uint16_t)0x4e52)

#endif
