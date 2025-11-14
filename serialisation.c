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