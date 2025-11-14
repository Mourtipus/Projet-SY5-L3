#include <unistd.h>
#include <stdint.h>
#include <endian.h>
#include <stdio.h> 
#include <stdlib.h>
#include "task.h"

int read_uint8_be(int fd, uint16_t *value) {
    uint16_t tmp;
    ssize_t res = read(fd, &tmp, sizeof(tmp));
    if (res != sizeof(tmp)) {
        perror("read_uint8_be");
        return -1;
    }
    *value = tmp;
    return 0;
}

int read_uint16_be(int fd, uint16_t *value) {
    uint16_t tmp;
    ssize_t res = read(fd, &tmp, sizeof(tmp));
    if (res != sizeof(tmp)) {
        perror("read_uint16_be");
        return -1;
    }
    *value = be16toh(tmp);
    return 0;
}

int read_uint32_be(int fd, uint32_t *value) {
    uint32_t tmp;
    ssize_t res = read(fd, &tmp, sizeof(tmp));
    if (res != sizeof(tmp)) {
        perror("read_uint32_be");
        return -1;
    }
    *value = be32toh(tmp);
    return 0;
}

int read_uint64_be(int fd, uint64_t *value) {
    uint64_t tmp;
    ssize_t res = read(fd, &tmp, sizeof(tmp));
    if (res != sizeof(tmp)) {
        perror("read_uint64_be");
        return -1;
    }
    *value = be64toh(tmp);
    return 0;
}

int read_string(int fd, string *out_string) {
    if (read_uint32_be(fd, &out_string->LENGTH) == -1) {
    	return -1;
    }
    if (out_string->LENGTH == 0) {
        out_string->DATA = NULL;
        return 0;
    }

    out_string->DATA = (uint8_t*)malloc(out_string->LENGTH + 1);
    if (!str_out->DATA) return -1;

    if (read(fd, out_string->DATA, out_string->LENGTH) != out_string->LENGTH) {
        free(out_string->DATA);
        out_string->DATA = NULL;
        return -1;
    }

    out_string->DATA[out_string->LENGTH+1]='\0';
    return 0;
}


int read_timing(int fd, timing *out_timing){
    if(read_uint64_be(fd,&out_timing->MINUTES)==-1){
        return -1;
    }
    if (read_uint32_be(fd,&out_timing->HOURS)==-1){
        return -1;
    }
    if (read_uint8_be(fd,&out_timing->DAYSOFWEEK)==-1){
        return -1;
    }
}
