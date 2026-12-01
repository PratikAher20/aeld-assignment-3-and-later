
NC = gcc

# CC ?= aarch64-none-linux-gnu-gcc
CCFLAGS ?= -Wall -Werror -g
LDFLAGS ?= -Wall -Werror -g

# For Assignment 5 Part 1 (Only Native Compilation)
default: aesdsocket


all: aesdsocket, aesdsocket_native

aesdsocket_cc.o: aesdsocket.c
	$(CC) $(CCFLAGS) -c aesdsocket_cc.c -o aesdsocket_cc.o

aesdsocket_cc: aesdsocket.o
	$(CC) $(LDFLAGS) aesdsocket_cc.o -o aesdsocket_cc

aesdsocket.o: aesdsocket.c
	$(NC) $(CCFLAGS) -c aesdsocket.c -o aesdsocket.o

aesdsocket: aesdsocket.o
	$(NC) $(LDFLAGS) aesdsocket.o -o aesdsocket

clean:
	rm -f aesdsocket_cc.o aesdsocket_cc aesdsocket aesdsocket.o