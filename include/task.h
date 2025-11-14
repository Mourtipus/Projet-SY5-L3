#ifndef TASK_H
#define TASK_H
#include <stdint.h>


typedef struct {
    uint32_t LENGTH;
    uint8_t *DATA; 
} string;

typedef struct { 
	uint64_t MINUTES;  
 	uint32_t HOURS;   
 	uint8_t DAYSOFWEEK;
 } timing;

typedef struct {
    uint32_t ARGC;
    string *ARGV;
} arguments;

typedef struct command command;

typedef struct {
    uint32_t NBCMDS;
    command *CMD;
} complex_command;

struct command {
    uint16_t TYPE;

    union {
        arguments ARGS;
        complex_command CMD;
    } content;
};