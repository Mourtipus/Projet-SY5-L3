#include <unistd.h>
#include <stdint.h>
#include <endian.h>
#include <stdio.h> 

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