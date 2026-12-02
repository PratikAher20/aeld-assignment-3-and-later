
# NC = gcc

# CC ?= aarch64-none-linux-gnu-gcc
# CCFLAGS ?= -Wall -Werror -g
# LDFLAGS ?= -Wall -Werror -g

# For Assignment 5 Part 1 (Only Native Compilation)
# default: aesdsocket


all: aesdsocket

aesdsocket.o: aesdsocket.c
	$(CC) $(CCFLAGS) -c aesdsocket.c -o aesdsocket.o

aesdsocket: aesdsocket.o
	$(CC) $(LDFLAGS) aesdsocket.o -o aesdsocket

# aesdsocket.o: aesdsocket.c
# 	$(NC) $(CCFLAGS) -c aesdsocket.c -o aesdsocket.o

# aesdsocket: aesdsocket.o
# 	$(NC) $(LDFLAGS) aesdsocket.o -o aesdsocket

clean:
	rm -f aesdsocket aesdsocket.o