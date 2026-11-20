#include <sys/types.h>
#include <sys/stat.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <syslog.h>

int fd, write_status;

int main(int argc, char *argv[]){

    openlog(NULL, 0, LOG_USER);

    if(argc != 3){
        
        syslog(LOG_ERR, "Invalid Number of Arguments: %d", argc);
        closelog();
        return 1;
    }

    fd = open(argv[1], O_WRONLY);
    if(fd == -1){
        
        syslog(LOG_ERR, "File unable to Open");
        closelog();
        return 1;
    }

    syslog(LOG_DEBUG, "Writing %s to %s", argv[2], argv[1]);
    write_status = write(fd, argv[2], strlen(argv[2]));    
    if(write_status == -1){
        syslog(LOG_ERR, "File Writing Error");
        return 1;
    }

    closelog();
    close(fd);
    return 0;

}