#include <unistd.h>
#include <stdint.h>
#include <endian.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "task.h"
#include <stdint.h>

int read_uint8_be(int fd, uint8_t *value)
{
    uint8_t tmp;
    ssize_t res = read(fd, &tmp, sizeof(tmp));
    if (res != sizeof(tmp))
    {
        perror("read_uint8_be");
        return -1;
    }
    *value = tmp;
    return 0;
}

int read_uint16_be(int fd, uint16_t *value)
{ // lit entier 16 entier Big Endian
    uint16_t tmp;
    ssize_t res = read(fd, &tmp, sizeof(tmp));
    if (res != sizeof(tmp))
    {
        perror("read_uint16_be");
        return -1;
    }
    *value = be16toh(tmp);
    return 0;
}

int read_uint32_be(int fd, uint32_t *value)
{ // lit entier 32 entier Big Endian
    uint32_t tmp;
    ssize_t res = read(fd, &tmp, sizeof(tmp));
    if (res != sizeof(tmp))
    {
        perror("read_uint32_be");
        return -1;
    }
    *value = be32toh(tmp);
    return 0;
}

int read_uint64_be(int fd, uint64_t *value)
{ // lit entier 64 entier Big Endian
    uint64_t tmp;
    ssize_t res = read(fd, &tmp, sizeof(tmp));
    if (res != sizeof(tmp))
    {
        perror("read_uint64_be");
        return -1;
    }
    *value = be64toh(tmp);
    return 0;
}

int read_string(int fd, string *out_string)
{
    if (read_uint32_be(fd, &out_string->LENGTH) == -1)
        return -1;

    // Limite augmentée à 10 Mo pour être large
    if (out_string->LENGTH > 10 * 1024 * 1024)
    {
        out_string->DATA = NULL;
        return -1;
    }

    if (out_string->LENGTH == 0)
    {
        out_string->DATA = NULL;
        return 0;
    }

    out_string->DATA = (uint8_t *)calloc(1, out_string->LENGTH + 8);
    if (out_string->DATA == NULL)
    {
        perror("calloc string");
        return -1;
    }

    // --- CORRECTION MAJEURE : Boucle de lecture ---
    size_t total_lu = 0;
    while (total_lu < out_string->LENGTH)
    {
        ssize_t lu = read(fd, out_string->DATA + total_lu, out_string->LENGTH - total_lu);
        if (lu <= 0)
        { // Erreur (-1) ou Fin de fichier prématurée (0)
            free(out_string->DATA);
            out_string->DATA = NULL;
            return -1;
        }
        total_lu += lu;
    }
    // ---------------------------------------------

    out_string->DATA[out_string->LENGTH] = '\0';
    return 0;
}

int read_timing(int fd, timing *out_timing)
{ // Lit structure timing
    if (read_uint64_be(fd, &out_timing->MINUTES) == -1)
    { // minute 64 bit
        return -1;
    }
    if (read_uint32_be(fd, &out_timing->HOURS) == -1)
    { // heures 32 bit
        return -1;
    }
    if (read_uint8_be(fd, &out_timing->DAYSOFWEEK) == -1)
    { // jour 8 bit
        return -1;
    }
    return 0;
}

int read_arguments(int fd, arguments *out_arguments)
{ // Lit une structure arguments
    if (read_uint32_be(fd, &out_arguments->ARGC) == -1)
    {
        return -1;
    }

    out_arguments->ARGV = (string *)malloc(out_arguments->ARGC * sizeof(string));
    if (out_arguments->ARGV == NULL)
    {
        return -1;
    }

    for (uint32_t i = 0; i < out_arguments->ARGC; i++)
    {
        if (read_string(fd, &out_arguments->ARGV[i]) == -1)
        { // En cas d'erreur,free tout ce qu'on a alloué
            for (uint32_t j = 0; j < i; j++)
            {
                free(out_arguments->ARGV[j].DATA);
            }
            free(out_arguments->ARGV);
            out_arguments->ARGV = NULL;
            out_arguments->ARGC = 0;
            return -1;
        }
    }
    return 0;
}

int write_uint8_be(int fd, uint8_t value) // ecrit 8 bits en big endian
{
    ssize_t res = write(fd, &value, sizeof(value));
    if (res != (ssize_t)sizeof(value))
    {
        perror("write_uint8_be");
        return -1;
    }
    return 0;
}

int write_uint16_be(int fd, uint16_t value) // ecrit 16 bits en big endian
{
    uint16_t tmp = htobe16(value);
    ssize_t res = write(fd, &tmp, sizeof(tmp));
    if (res != (ssize_t)sizeof(tmp))
    {
        perror("write_uint16_be");
        return -1;
    }
    return 0;
}

int write_uint32_be(int fd, uint32_t value) // ecrit 32 bits en big endian
{
    uint32_t tmp = htobe32(value);
    ssize_t res = write(fd, &tmp, sizeof(tmp));
    if (res != (ssize_t)sizeof(tmp))
    {
        perror("write_uint32_be");
        return -1;
    }
    return 0;
}

int write_uint64_be(int fd, uint64_t value) // ecrit 64 bits en big endian
{
    uint64_t tmp = htobe64(value);
    ssize_t res = write(fd, &tmp, sizeof(tmp));
    if (res != (ssize_t)sizeof(tmp))
    {
        perror("write_uint64_be");
        return -1;
    }
    return 0;
}

int write_string(int fd, const string *str)
{
    if (write_uint32_be(fd, str->LENGTH) == -1)
        return -1;

    if (str->LENGTH == 0)
        return 0;

    ssize_t res = write(fd, str->DATA, str->LENGTH);
    if (res != (ssize_t)str->LENGTH)
    {
        perror("write_string");
        return -1;
    }
    return 0;
}

int write_timing(int fd, const timing *t)
{
    if (write_uint64_be(fd, t->MINUTES) == -1)
        return -1;
    if (write_uint32_be(fd, t->HOURS) == -1)
        return -1;
    if (write_uint8_be(fd, t->DAYSOFWEEK) == -1)
        return -1;

    return 0;
}

int write_arguments(int fd, const arguments *args)
{
    if (write_uint32_be(fd, args->ARGC) == -1)
        return -1;

    for (uint32_t i = 0; i < args->ARGC; i++)
    {
        if (write_string(fd, &args->ARGV[i]) == -1)
            return -1;
    }
    return 0;
}

int write_command_tree(int fd, const command *cmd)
{
    write_uint16_be(fd, cmd->TYPE);
    if (cmd->TYPE == TYPE_SI)
    {
        return write_arguments(fd, &cmd->content.ARGS);
    }
    else if (cmd->TYPE == TYPE_SQ || cmd->TYPE == TYPE_PL)
    {

        write_uint32_be(fd, cmd->content.CMD.NBCMDS);
        for (uint32_t i = 0; i < cmd->content.CMD.NBCMDS; i++)
            write_command_tree(fd, &cmd->content.CMD.CMD[i]);
    }
    else if (cmd->TYPE == TYPE_IF)
    {

        write_command_tree(fd, cmd->content.IF.condition);
        write_command_tree(fd, cmd->content.IF.then_branch);
        uint8_t has_else = (cmd->content.IF.else_branch != NULL);
        write_uint8_be(fd, has_else);
        if (has_else)
            write_command_tree(fd, cmd->content.IF.else_branch);
    }

    return 0;
}

char *get_command_string(command *cmd)
{
    size_t cap = 4096;
    char *buffer = calloc(cap, 1);
    if (!buffer)
        return NULL;

    size_t len = 0;

    if (cmd->TYPE == TYPE_SI)
    {
        arguments *args = &cmd->content.ARGS;

        for (uint32_t i = 0; i < args->ARGC; i++)
        {
            size_t arglen = strlen((char *)args->ARGV[i].DATA);

            /* +1 pour l'espace éventuel */
            if (len + arglen + 2 >= cap)
                break; // sécurité anti débordement

            memcpy(buffer + len, args->ARGV[i].DATA, arglen);
            len += arglen;

            if (i < args->ARGC - 1)
                buffer[len++] = ' ';
        }
    }
    else if (cmd->TYPE == TYPE_SQ)
    {
        if (len + 1 < cap)
            buffer[len++] = '(';

        complex_command *seq = &cmd->content.CMD;

        for (uint32_t i = 0; i < seq->NBCMDS; i++)
        {
            char *sub = get_command_string(&seq->CMD[i]);
            if (sub)
            {
                size_t sublen = strlen(sub);
                if (len + sublen + 2 < cap)
                {
                    memcpy(buffer + len, sub, sublen);
                    len += sublen;
                }
                free(sub);
            }

            if (i < seq->NBCMDS - 1 && len + 2 < cap)
            {
                buffer[len++] = ';';
                buffer[len++] = ' ';
            }
        }

        if (len + 1 < cap)
            buffer[len++] = ')';
    }

    buffer[len] = '\0';
    return buffer;
}

int read_command_tree(int fd, command *cmd)
{
    if (read_uint16_be(fd, &cmd->TYPE) != 0)
        return -1;

    if (cmd->TYPE == TYPE_SI)
    {
        if (read_uint32_be(fd, &cmd->content.ARGS.ARGC) != 0)
            return -1;
        cmd->content.ARGS.ARGV = malloc(cmd->content.ARGS.ARGC * sizeof(string));
        for (uint32_t i = 0; i < cmd->content.ARGS.ARGC; i++)
            if (read_string(fd, &cmd->content.ARGS.ARGV[i]) != 0)
                return -1;
    }
    else if (cmd->TYPE == TYPE_SQ || cmd->TYPE == TYPE_PL)
    {
        if (read_uint32_be(fd, &cmd->content.CMD.NBCMDS) != 0)
            return -1;
        cmd->content.CMD.CMD = malloc(cmd->content.CMD.NBCMDS * sizeof(command));
        for (uint32_t i = 0; i < cmd->content.CMD.NBCMDS; i++)
            if (read_command_tree(fd, &cmd->content.CMD.CMD[i]) != 0)
                return -1;
    }
    else if (cmd->TYPE == TYPE_IF)
    {
        cmd->content.IF.condition = malloc(sizeof(command));
        read_command_tree(fd, cmd->content.IF.condition);
        cmd->content.IF.then_branch = malloc(sizeof(command));
        read_command_tree(fd, cmd->content.IF.then_branch);

        uint8_t has_else;
        read_uint8_be(fd, &has_else);
        if (has_else)
        {
            cmd->content.IF.else_branch = malloc(sizeof(command));
            read_command_tree(fd, cmd->content.IF.else_branch);
        }
        else
            cmd->content.IF.else_branch = NULL;
    }
    return 0;
}