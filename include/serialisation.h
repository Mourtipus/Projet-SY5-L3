#ifndef SERIALISATION_H
#define SERIALISATION_H

#include <stdint.h>
#include <unistd.h>
#include "task.h" // Pour les types timing, arguments, etc.

int read_uint8_be(int fd, uint8_t *value);
int read_uint16_be(int fd, uint16_t *value);
int read_uint32_be(int fd, uint32_t *value);
int read_uint64_be(int fd, uint64_t *value);
int read_string(int fd, string *out_string);
int read_timing(int fd, timing *out_timing);
int read_arguments(int fd, arguments *out_arguments);
int read_command_tree(int fd, command *cmd);
int write_uint8_be(int fd, uint8_t value);
int write_uint16_be(int fd, uint16_t value);
int write_uint32_be(int fd, uint32_t value);
int write_uint64_be(int fd, uint64_t value);
int write_string(int fd, const string *s);
int write_timing(int fd, const timing *t);
int write_arguments(int fd, const arguments *args);
char *get_command_string(command *cmd);
int write_command_tree(int fd, const command *cmd);
#endif