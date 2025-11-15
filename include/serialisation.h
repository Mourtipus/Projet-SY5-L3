#ifndef SERIALISATION_H
#define SERIALISATION_H

#include <stdint.h>
#include <unistd.h>
#include "task.h" // Pour les types timing, arguments, etc.

/*
 * Fonctions de Désérialisation (Lecture)
 * (Implémentées dans serialisation.c)
 */

int read_uint8_be(int fd, uint8_t *value);
int read_uint16_be(int fd, uint16_t *value);
int read_uint32_be(int fd, uint32_t *value);
int read_uint64_be(int fd, uint64_t *value);
int read_string(int fd, string *out_string);
int read_timing(int fd, timing *out_timing);
int read_arguments(int fd, arguments *out_arguments);

#endif // SERIALISATION_H