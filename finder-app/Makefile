
# CROSS_TOOL_CHAIN_PATH = /home/pratik/Documents/Coursera/Linux_Course/Arm_Toolchain/Installation_Folder/arm-gnu-toolchain-13.3.rel1-x86_64-aarch64-none-linux-gnu/bin
# CROSS_COMPILE = aarch64-none-linux-gnu-

# Updating Makefile to make it compatible with buildroot

all: writer

writer.o: writer.c
	$(CC) $(CCFLAGS) -c writer.c

writer: writer.o
	$(CC) $(LDFLAGS) writer.o -o writer

# default: 
# 	gcc -c -g -Wall writer.c -o writer.o
# 	gcc writer.o -o writer	

# CROSS_COMPILE:
# 	$(CROSS_COMPILE)gcc -g -Wall -Werror -c writer.c -o writer.o
# 	$(CROSS_COMPILE)gcc -Wall -Werror -g writer.o -o writer

# clean:
# 	rm ./writer -f *.o

clean:
	rm -f writer.o writer