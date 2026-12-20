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
#include <pthread.h>
#include <errno.h>
#include "queue.h"

#define BUF_SIZE 1024

#define USE_AESD_CHAR_DEVICE 1

#ifdef USE_AESD_CHAR_DEVICE
#define STORE_PATH "/dev/aesdchar"
#else
#define STORE_PATH "/var/tmp/aesdsocketdata"
#endif

struct client_node{
    pthread_t tid;
    int client_fd;
    struct sockaddr client_addr;
    socklen_t addr_len;
    bool completed;
    SLIST_ENTRY(client_node) entries;
};

SLIST_HEAD(client_slist_head, client_node);

static struct client_slist_head head;
static pthread_mutex_t list_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t done_cond = PTHREAD_COND_INITIALIZER;
static bool server_stopping = false;

pthread_t timer_tid;
pthread_t reaper_tid;

static void list_add(struct client_node *node) {
    pthread_mutex_lock(&list_mutex);
    SLIST_INSERT_HEAD(&head, node, entries);
    pthread_mutex_unlock(&list_mutex);
}

int total_num_bytes=0;

void* timer_thread_fn(void *){

    char out_str[80];
    struct tm timeinfo;

    time_t t, t_temp;
    struct tm *tmp;

    while(!server_stopping){

        pthread_mutex_lock(&list_mutex);

        int fd = open(STORE_PATH, O_RDWR | O_CREAT | O_APPEND, 0644);
        if(fd == -1){
            pthread_mutex_unlock(&list_mutex);
            syslog(LOG_ERR, "Failed to open file %s", STORE_PATH);
            return NULL;
        }

        t = time(NULL);
        t_temp = t;
        // printf("Current time %ld\n", t);
        tmp = localtime_r(&t, &timeinfo);
        if (tmp == NULL) {
            perror("localtime");
            exit(EXIT_FAILURE);
        }

        int num_byte_ret = strftime(out_str, sizeof(out_str), "timestamp:%a, %d %b %Y %T\n", &timeinfo);
    
        if(num_byte_ret == 0){
            fprintf(stderr, "strftime returned 0");
            exit(EXIT_FAILURE);
        }

        int written_bytes = write(fd, out_str, num_byte_ret);

        if(written_bytes > 0){
            total_num_bytes += (int)written_bytes;
        }

        close(fd);
        
        pthread_mutex_unlock(&list_mutex);

        // do
        // {
        //     t = time(NULL);
        // } while (t - t_temp < 10);

        for(int i=0; i<10 && !server_stopping; i++) sleep(1);

        
    }

    return NULL;

}

static void *handle_client(void *arg) {
    struct client_node *node = (struct client_node *)arg;
    // char buffer[BUF_SIZE];

    // struct sockaddr client_addr;
    // socklen_t addr_size;
    // addr_size = sizeof(client_addr);

    char client_IP[16] = {0};
    socklen_t client_IP_len;
    client_IP_len = sizeof(client_IP);

    char *buff;
    int total_capacity_size = 2048;

    int num_bytes_Rx =0;
    // int packet_bytes=0;
    // int total_num_bytes=0;


    // ssize_t bytes_read;
    // while ((bytes_read = recv(node->client_fd, buffer, sizeof(buffer) - 1, 0)) > 0) {
    //     buffer[bytes_read] = '\0';
    //     send(node->client_fd, buffer, (size_t)bytes_read, 0);
    // }

    // close(node->client_fd);
    // node->client_fd = -1;

    getnameinfo((struct sockaddr*)&(node->client_addr), node->addr_len, client_IP, client_IP_len, NULL, 0, NI_NUMERICHOST);

    syslog(LOG_DEBUG, "Accepted connection from %s", client_IP);

    buff = (char*) malloc(total_capacity_size);


    pthread_mutex_lock(&list_mutex);
    int fd = open(STORE_PATH, O_RDWR | O_CREAT | O_APPEND, 0644);
    if(fd == -1){
        free(buff);
        syslog(LOG_ERR, "Failed to open file %s with", STORE_PATH);
        pthread_mutex_unlock(&list_mutex);
        node->completed = true;
        pthread_cond_signal(&done_cond);
        close(node->client_fd);
        return NULL;
    }

    // total_num_bytes = 0;

    while(1){

        num_bytes_Rx = 0;

        num_bytes_Rx = recv(node->client_fd, (void *) buff, 1024, 0); 

        if(num_bytes_Rx == 0 | num_bytes_Rx == -1){
            free(buff);
            break;
        }

        total_num_bytes += num_bytes_Rx;

        if(total_num_bytes > total_capacity_size){
            char *temp = (char *) realloc(buff, total_capacity_size + 2048);
            if(temp == NULL){
                free(buff);
                exit(1);
            }
            total_capacity_size += 2048;
            buff = temp;
        }

        write(fd, buff, num_bytes_Rx);  

        if(buff[num_bytes_Rx-1] == '\n'){
            free(buff);
            break;
        }


    }


    close(fd);
    pthread_mutex_unlock(&list_mutex);


    pthread_mutex_lock(&list_mutex);

    int fd_r = open(STORE_PATH, O_RDONLY);
    if (fd_r == -1) {
        node->completed = true;
        pthread_cond_signal(&done_cond);
        syslog(LOG_ERR, "Failed to open file %s", STORE_PATH);
        pthread_mutex_unlock(&list_mutex);
        close(node->client_fd);
        return NULL;
    }

    char read_buf[BUF_SIZE];
    ssize_t bytes_read;
    while ((bytes_read = read(fd_r, read_buf, sizeof(read_buf))) > 0) {
        ssize_t total_sent = 0;
        while (total_sent < bytes_read) {
            ssize_t sent = send(node->client_fd,
                                read_buf + total_sent,
                                (size_t)(bytes_read - total_sent),
                                0);
            if (sent <= 0) {
                break;
            }
            total_sent += sent;
        }
    }

    close(fd_r);
    node->completed = true;
    pthread_cond_signal(&done_cond);
    pthread_mutex_unlock(&list_mutex);

    close(node->client_fd);
    return NULL;


}

static void *reaper_thread_fn(void *arg) {
    (void)arg;

    while (true) {
        pthread_mutex_lock(&list_mutex);

        while (true) {
            struct client_node *np = NULL;
            struct client_node *np_temp = NULL;
            struct client_node *finished = NULL;

            SLIST_FOREACH_SAFE(np, &head, entries, np_temp) {
                if (np->completed) {
                    SLIST_REMOVE(&head, np, client_node, entries);
                    finished = np;
                    break;
                }
            }

            if (finished != NULL) {
                pthread_mutex_unlock(&list_mutex);
                pthread_join(finished->tid, NULL);
                free(finished);
                pthread_mutex_lock(&list_mutex);
                continue;
            }

            if (server_stopping && SLIST_EMPTY(&head)) {
                pthread_mutex_unlock(&list_mutex);
                return NULL;
            }

            pthread_cond_wait(&done_cond, &list_mutex);
        }
    }
}

int socketfd;

void sigchld_handler(int sig) {
    (void)sig; // quiet unused variable warning
    printf("Caught signal, exiting\n");
    server_stopping = true;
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

    socketfd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if(socketfd == -1){
        freeaddrinfo(res);
        return -1;
    }

    // If the port is occupied
    if(setsockopt(socketfd, SOL_SOCKET, SO_REUSEPORT, &opt, sizeof(opt)) <0)
    {
        perror("setsocketopt(SO_REUSEPORT) failed");
        freeaddrinfo(res);
        close(socketfd);
        return -1;
    }

    if(setsockopt(socketfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) <0)
    {
        perror("setsocketopt(SO_REUSEPORT) failed");
        freeaddrinfo(res);
        close(socketfd);
        return -1;
    }

    int bind_return = bind(socketfd, res->ai_addr, res->ai_addrlen);
    if(bind_return == -1){
        freeaddrinfo(res);
        perror("bind");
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
    int new_fd;

    SLIST_INIT(&head);

    #ifndef USE_AESD_CHAR_DEVICE
        // if (pthread_create(&timer_tid, NULL, timer_thread_fn, NULL) != 0) {
        //     perror("pthread_create reaper");
        //     close(socketfd);
        //     return EXIT_FAILURE;
        // }
    #endif


    if (pthread_create(&reaper_tid, NULL, reaper_thread_fn, NULL) != 0) {
        perror("pthread_create reaper");
        close(socketfd);
        pthread_join(timer_tid, NULL);
        return EXIT_FAILURE;
    }
    

    while(!server_stopping){

        new_fd = accept(socketfd, &client_addr, & addr_size);
        if(new_fd == -1){
            close(new_fd);
            break;
        }

        struct client_node *node = malloc(sizeof(*node));
        if(!node){
            perror("malloc");
            close(new_fd);
            continue;
        }

        node->client_fd = new_fd;
        node->client_addr = client_addr;
        node->addr_len = addr_size;
        node->completed = false;
        list_add(node);

        if (pthread_create(&node->tid, NULL, handle_client, node) != 0) {
            perror("pthread_create client");
            close(new_fd);

            pthread_mutex_lock(&list_mutex);
            SLIST_REMOVE(&head, node, client_node, entries);
            pthread_mutex_unlock(&list_mutex);
            free(node);
            continue;
        }        
    
    }

    pthread_mutex_lock(&list_mutex);
    pthread_cond_broadcast(&done_cond);
    pthread_mutex_unlock(&list_mutex);

    pthread_join(reaper_tid, NULL);
    pthread_join(timer_tid, NULL);
    // printf("Out of while Loop\n");
    syslog(LOG_DEBUG, "Out of While Loop\n");
    close(socketfd);
    close(new_fd);

    #ifndef USE_AESD_CHAR_DEVICE
        if(unlink(STORE_PATH) == 0){
            printf("deleted %s\n", STORE_PATH);
        }
        else
        {
            perror("unlink error");
        }
    #endif

    pthread_mutex_destroy(&list_mutex);
    pthread_cond_destroy(&done_cond);


    closelog();    


    return 0;
}