CC = gcc
CFLAGS = -Wall -Wextra -Iinclude -g -Wno-format-truncation

SRCS_ERR = src/erraid.c src/analyzer.c src/serialisation.c src/calendar.c src/executor.c src/erraid_support.c src/communication.c
SRCS_TAD = src/tadmor.c src/serialisation.c

OBJS_ERR = $(SRCS_ERR:.c=.o)
OBJS_TAD = $(SRCS_TAD:.c=.o)

all: erraid tadmor

erraid: $(OBJS_ERR)
	$(CC) $(CFLAGS) $^ -o erraid

tadmor: $(OBJS_TAD)
	$(CC) $(CFLAGS) $^ -o tadmor

clean:
	rm -f src/*.o

distclean: clean
	rm -f erraid tadmor

.PHONY: all clean distclean
