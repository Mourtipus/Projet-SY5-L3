CC = gcc
CFLAGS = -Wall -Wextra -Iinclude -g

SRCDIR = src
OBJDIR = obj

# Programmes à construire
TARGETS = erraid tadmor

# Fichiers source
ERRAID_SRCS = $(SRCDIR)/erraid.c \
              $(SRCDIR)/task_parser.c \
              $(SRCDIR)/serialisation.c \
              $(SRCDIR)/scheduler.c \
              $(SRCDIR)/executor.c

TADMOR_SRCS = $(SRCDIR)/tadmor.c

ERRAID_OBJS = $(ERRAID_SRCS:$(SRCDIR)/%.c=$(OBJDIR)/%.o)
TADMOR_OBJS = $(TADMOR_SRCS:$(SRCDIR)/%.c=$(OBJDIR)/%.o)

all: $(TARGETS)

erraid: $(ERRAID_OBJS)
	$(CC) $(CFLAGS) $^ -o $@

tadmor: $(TADMOR_OBJS)
	$(CC) $(CFLAGS) $^ -o $@


$(OBJDIR)/%.o: $(SRCDIR)/%.c
	mkdir -p $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(OBJDIR)

distclean: clean
	rm -f $(TARGETS)

.PHONY: all clean distclean
