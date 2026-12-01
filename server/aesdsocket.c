#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <syslog.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/signal.h>
#include <stdbool.h>
#include <sys/stat.h>

void sigchld_handler(int sig) {
    (void)sig; // quiet unused variable warning
    printf("Caught signal, exiting\n");
}

void daemonize() {
    pid_t pid;

    // 1. Fork off the parent process
    pid = fork();
    if (pid < 0) exit(EXIT_FAILURE);
    if (pid > 0) exit(EXIT_SUCCESS); // Terminate parent

    // 2. Create a unique Session ID (SID) to detach from the terminal
    if (setsid() < 0) exit(EXIT_FAILURE);

    // 3. Catch or ignore standard POSIX signals
    signal(SIGCHLD, SIG_IGN);
    signal(SIGHUP, SIG_IGN);

    // 4. Fork a second time to ensure the daemon can never re-acquire a terminal
    pid = fork();
    if (pid < 0) exit(EXIT_FAILURE);
    if (pid > 0) exit(EXIT_SUCCESS);

    // 5. Set safe file permissions for new files
    umask(0);

    // 6. Change working directory to root (prevents unmounting drives)
    if (chdir("/") < 0) exit(EXIT_FAILURE);

    // 7. Close standard file descriptors (stdin, stdout, stderr)
    close(STDIN_FILENO);
    close(STDOUT_FILENO);
    close(STDERR_FILENO);
}


int main(int argc, char* argv[]){

    bool daemonize_flg = false;
    int opt = 1;

    if (argc > 1 && strcmp(argv[1], "-d") == 0) {
    // Make this process run quietly in the background
       daemonize_flg = true;
    }

    struct sigaction sa;
    struct addrinfo hints, *res;
    openlog(NULL, 0, LOG_USER);
    
    memset(&hints, 0, sizeof hints);
    hints.ai_flags = AI_PASSIVE;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    int get_add_status = getaddrinfo(NULL, "9000", &hints, &res);

    if(get_add_status != 0){
        return 1;
    }

    int socketfd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if(socketfd == -1){
        freeaddrinfo(res);
        return -1;
    }

    // If the port is occupied
    if (setsockopt(socketfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt(SO_REUSEADDR) failed");
        close(socketfd);
        exit(EXIT_FAILURE);
    }

    int bind_return = bind(socketfd, res->ai_addr, res->ai_addrlen);
    if(bind_return == -1){
        freeaddrinfo(res);
        return -1;
    }

    if (daemonize_flg) {
        printf("Running in daemon\n");
        daemonize();
    }

    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    if (sigaction(SIGINT, &sa, NULL) == -1) {
        perror("sigaction");
        exit(1);
    }
    if (sigaction(SIGTERM, &sa, NULL) == -1) {
        perror("sigaction");
        exit(1);
    }

    freeaddrinfo(res);


    int listen_return = listen(socketfd, 1);
    if(listen_return == -1){
        return -1;
    }

    struct sockaddr client_addr;
    socklen_t addr_size;
    addr_size = sizeof(client_addr);

    char client_IP[16];
    socklen_t client_IP_len;
    client_IP_len = sizeof(client_IP);


    char *buff;
    int total_capacity_size = 1024;

    int num_bytes_Rx =0;
    int total_num_bytes=0;
    

    while(1){

        int new_fd = accept(socketfd, &client_addr, & addr_size);
        if(new_fd == -1){
            return -1;
        }

        getnameinfo(&client_addr, addr_size, client_IP, client_IP_len, NULL, 0, AI_NUMERICHOST);

        syslog(LOG_DEBUG, "Accepted connection from %s", client_IP);

        buff = (char*) malloc(total_capacity_size);

        int fd = open("/var/tmp/aesdsocketdata", O_RDWR | O_CREAT | O_APPEND, 0644);
        if(fd == -1){
            return 1;
        }

        // total_num_bytes = 0;

        while(1){

            num_bytes_Rx = 0;

            num_bytes_Rx = recv(new_fd, (void *) buff, 1024, 0); 

            if(num_bytes_Rx == 0){
                free(buff);
                break;
            }

            total_num_bytes += num_bytes_Rx;

            if(total_num_bytes > total_capacity_size){
                char *temp = (char *) realloc(buff, total_capacity_size + 1024);
                if(temp == NULL){
                    free(buff);
                    exit(1);
                }
                total_capacity_size += 1024;
                buff = temp;
            }

            write(fd, buff, num_bytes_Rx);  

            if(buff[num_bytes_Rx-1] == '\n'){
                free(buff);
                break;
            }

    
        }


        close(fd);

        int fd_r = open("/var/tmp/aesdsocketdata", O_RDWR | O_CREAT | O_APPEND, 0644);
        if(fd_r == -1){
            close(new_fd);
            return 1;
        }        

        char* buff_read = (char*) malloc(total_capacity_size);

        // printf("Number of bytes to read: %d\n", total_num_bytes);
        
        read(fd_r, buff_read, total_num_bytes);

        // printf("Content Read back from File %s\n", buff_read);

        send(new_fd, buff_read, total_num_bytes, 0);

        free(buff_read);        
        close(new_fd);
        // syslog(LOG_DEBUG, "Closed connection from %s", client_IP);       
        close(fd_r);  
        
    }


    closelog();    


    return 0;
}