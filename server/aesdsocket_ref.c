#define _GNU_SOURCE          // Exposes GNU/POSIX extensions
#define _POSIX_C_SOURCE 200112L // Exposes getaddrinfo and addrinfo

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <sys/wait.h>
#include <signal.h>
#include <poll.h>
#include <stdbool.h>
#include <getopt.h>
#include <sys/stat.h>

#define MYPORT "9000"  // the port users will be connecting to
#define BACKLOG 150     // how many pending connections queue holds
#define MAXDATASIZE 100 // max number of bytes we can get at once
#define MAXTOTALSIZE 30720 // max number of byte we can get

// 2. Define the signal handler function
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

int main(int argc, char *argv[])
{
    bool run_as_daemon = false;

    if (argc > 1 && strcmp(argv[1], "-d") == 0) {
        // Make this process run quietly in the background
        run_as_daemon = true;
    }

    struct sockaddr_storage their_addr;
    socklen_t addr_size;
    struct addrinfo hints, *res;
    int status;
    int _soc, new_fd;
    char s[INET_ADDRSTRLEN];
    struct pollfd pfd;
    struct sigaction sa;
    int opt = 1; // Flag to enable option
    FILE *file = fopen("/var/tmp/aesdsocketdata", "w+");
    if (file == NULL) {
        perror("File error");
        exit(1);
    }    

    // Load address struct with getaddrinfo
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET; // IPv4
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;     // Fill in my local IP for me

    if ((status = getaddrinfo(NULL, MYPORT, &hints, &res) != 0)) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(status));
        return 1;
    }

    // Make a socket
    _soc = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (_soc == -1) {
        perror("Failed to init socket!!!");
        return 1;
    }

    // Set the SO_REUSEADDR option (CRITICAL STEP)
    if (setsockopt(_soc, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt(SO_REUSEADDR) failed");
        close(_soc);
        exit(EXIT_FAILURE);
    }

    // Connect to a port
    if(bind(_soc, res->ai_addr, res->ai_addrlen) == -1) {
        perror("Failed to start binding to port 9000!!!");
        return 1;
    }

    if (run_as_daemon) {
        printf("Running in daemon\n");
        daemonize();
    }

    // Handle terminal signal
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

    freeaddrinfo(res); // free the linked list

    // I'm listening
    if(listen(_soc, BACKLOG)) {
        perror("Failed to listen!!!");
        return 1;
    }

    // Poll configure
    pfd.fd = _soc;
    pfd.events = POLLIN;

    printf("pollserver: waiting for data ...\n");

    
    addr_size = sizeof their_addr;
    size_t capacity = 1024;
    char *master_buffer = calloc(capacity, sizeof(char*));
    size_t total_read = 0;
    char chunk[512];
    int bytes_received;
    for(;;) {
        int poll_count = poll(&pfd, 1, -1);
        
        if (poll_count == -1) {
            if (errno == EINTR) {break;}
            
            perror("poll");
            exit(1);
        }

        
        if ((pfd.revents & (POLLIN | POLLHUP))) {
            // Accept incomming connection
            new_fd = accept(_soc, (struct sockaddr *)&their_addr, &addr_size);
            if (new_fd == -1) {
                perror("Failed to accept");
                return 1;
            }
            
            inet_ntop(their_addr.ss_family, &((struct sockaddr_in *)&their_addr)->sin_addr, s, sizeof(s));
            printf("Accepted connection from %s\n", s);
            
            // Receving data from socket
            total_read = 0;
            while(1) {
                bytes_received = recv(new_fd, chunk, sizeof(chunk), 0);
                if (bytes_received == -1) {
                    perror("recv");
                    exit(1);
                }
                if (bytes_received == 0) {
                    printf("Leaving poll ...\n");
                    break;
                }
                if (total_read + bytes_received >= capacity) {
                    capacity += 1024;
                    if (capacity >= MAXTOTALSIZE) {
                        printf("Exceed the allowed total size!!!\n");
                        break;
                    }
                    master_buffer = realloc(master_buffer, capacity);
                }
                memcpy(master_buffer + total_read, chunk, bytes_received);
                total_read += bytes_received;

                if (chunk[bytes_received -1] == '\n') {
                    break;
                }
            }
            printf("Received: %s\n", master_buffer);

            printf("Saved received data to %s\n", "/var/tmp/aesdsocketdata");
            fprintf(file, "%s", master_buffer);
            fflush(file); // Force data out of RAM buffer and onto the disk
            
            // CRITICAL: Reset pointer AND clear the EOF flags
            rewind(file);

            // Read data from file and transfer it
            char *tx_buf = malloc(strlen(master_buffer));
            while(fgets(tx_buf, sizeof(tx_buf), file) != NULL) {
                send(new_fd, tx_buf, strlen(tx_buf), 0);
                printf("Read and send: %s\n", tx_buf);
            }
            
            // Close the client socket so you can accept the next 'nc' command
            close(new_fd);
            free(tx_buf);
        }
    }
    
    free(master_buffer);
    fclose(file);
    close(_soc);
    printf("Closed connection from %s\n", s);

    return EXIT_SUCCESS;
}