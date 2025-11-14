#include <unistd.h>
#include <stdint.h>
#include <endian.h>
#include <stdio.h>
#include <stdlib.h>
#include "task.h"
#ifdef _WIN32
#include <stdint.h>

static uint16_t be16toh(uint16_t x)
{
    return (x >> 8) | (x << 8);
}

static uint32_t be32toh(uint32_t x)
{
    return ((x & 0x000000FFU) << 24) |
           ((x & 0x0000FF00U) << 8) |
           ((x & 0x00FF0000U) >> 8) |
           ((x & 0xFF000000U) >> 24);
}

static uint64_t be64toh(uint64_t x)
{
    return ((x & 0x00000000000000FFULL) << 56) |
           ((x & 0x000000000000FF00ULL) << 40) |
           ((x & 0x0000000000FF0000ULL) << 24) |
           ((x & 0x00000000FF000000ULL) << 8) |
           ((x & 0x000000FF00000000ULL) >> 8) |
           ((x & 0x0000FF0000000000ULL) >> 24) |
           ((x & 0x00FF000000000000ULL) >> 40) |
           ((x & 0xFF00000000000000ULL) >> 56);
}

#else
#include <endian.h>
#endif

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
{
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
{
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
{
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
    {
        return -1;
    }
    if (out_string->LENGTH == 0)
    {
        out_string->DATA = NULL;
        return 0;
    }

    out_string->DATA = (uint8_t *)malloc(out_string->LENGTH + 1);
    if (!out_string->DATA)
        return -1;

    if (read(fd, out_string->DATA, out_string->LENGTH) != out_string->LENGTH)
    {
        free(out_string->DATA);
        out_string->DATA = NULL;
        return -1;
    }

    out_string->DATA[out_string->LENGTH] = '\0';
    return 0;
}

int read_timing(int fd, timing *out_timing)
{
    if (read_uint64_be(fd, &out_timing->MINUTES) == -1)
    {
        return -1;
    }
    if (read_uint32_be(fd, &out_timing->HOURS) == -1)
    {
        return -1;
    }
    if (read_uint8_be(fd, &out_timing->DAYSOFWEEK) == -1)
    {
        return -1;
    }
    return 0;
}

int read_arguments(int fd, arguments *out_arguments)
{
    if (read_uint32_be(fd, &out_arguments->ARGC) == -1)
    {
        return -1;
    }

    out_arguments->ARGV = (string *)malloc(out_arguments->ARGC * sizeof(string));
    if (!out_arguments->ARGV)
        return -1;

    for (uint32_t i = 0; i < out_arguments->ARGC; i++)
    {
        if (read_string(fd, &out_arguments->ARGV[i]) == -1)
        {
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
