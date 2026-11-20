
CROSS_TOOL_CHAIN_PATH = /home/pratik/Documents/Coursera/Linux_Course/Arm_Toolchain/Installation_Folder/arm-gnu-toolchain-13.3.rel1-x86_64-aarch64-none-linux-gnu/bin

default: 
	gcc -c -g -Wall writer.c -o writer.o
	gcc writer.o -o writer	

CROSS_COMPILE:
	$(CROSS_TOOL_CHAIN_PATH)/aarch64-none-linux-gnu-gcc -c -g -Wall writer.c -o writer.o
	$(CROSS_TOOL_CHAIN_PATH)/aarch64-none-linux-gnu-gcc writer.o -o writer

clean:
	rm ./writer -f *.o