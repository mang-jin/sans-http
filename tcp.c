#include <stdio.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h> // read(), write(), close()
#include <stdbool.h>
#include <signal.h>

#include "parse.h"

#define MAX 80
#define PORT 8080

int write_all(int fd, const void *buf, size_t len)
{
    const char *ptr = buf;

    while (len > 0) {
        ssize_t n = write(fd, ptr, len);

        if (n <= 0) {
            return -1;
        }

        ptr += n;
        len -= n;
    }

    return 0;
}

#define MIME(mime, data) mime, data, sizeof(data)-1
void http_send(int connfd, int status, const char *mime, const char *data, size_t data_len)
{
    int header_len = snprintf(NULL,0, "HTTP/1.1 %d OK\r\nContent-Type: %s\r\nContent-Length: %zu\r\n\r\n", status, mime, data_len);
    char *header = malloc(header_len+1);
    snprintf(header, header_len+1, "HTTP/1.1 %d OK\r\nContent-Type: %s\r\nContent-Length: %zu\r\n\r\n", status, mime, data_len);

    int body_len = snprintf(NULL, 0, "%.*s", (int)data_len, data);
    char *body = malloc(body_len+1);
    snprintf(body, body_len+1, "%.*s", (int)data_len, data);

    write_all(connfd, header, header_len);
    write_all(connfd, body, body_len);
    free(header);
    free(body);
}

// Function designed for chat between client and server.
void func(int connfd)
{
    size_t raw_request_len = 0;
    size_t raw_request_cap = 2;
    char *raw_request = malloc(raw_request_cap+1);
    raw_request[raw_request_len] = '\0';

    size_t header_size;

    struct request_line line = {0};
    struct header headers[32];
    size_t header_count = 32;

    bool header_end = false;
    int body_type = 0; // 0 = no body, 1 = nbytes, 2 = chunk
    long long body_len = 0;

    char buff[MAX];
    // infinite loop for chat
    http_send(connfd, 200, MIME("text/plain", "hello"));
    for (;;) {
        memset(buff, 0, MAX);
        // read the message from client and copy it in buffer
        ssize_t n = read(connfd, buff, sizeof(buff));
        if (n<=0) break;

        if (raw_request_cap-raw_request_len < n) {
            if (n<=raw_request_cap*2) raw_request_cap*=2;
            else raw_request_cap+=n*2;
            char *data = realloc(raw_request, raw_request_cap);
            if (data == NULL) {
                perror("realloc() failed");
                return;
            }
            raw_request = data;
        }
        memcpy(raw_request+raw_request_len, buff, n);
        raw_request_len+=n;
        // raw_request[raw_request_len] = '\0';
        if (!header_end && parse_header(&line, raw_request, raw_request_len, headers, &header_count, &header_size)==PARSE_ERR_NONE) {
            header_end = true;
            sv_print(line.method); printf(" "); sv_print(line.path); printf("\n");

            struct header *content_length_header = find_header(headers, "Content-Length", header_count);
            long long content_length;
            if (content_length_header != NULL && strntoll(content_length_header->value.ptr, content_length_header->value.len, &content_length)) {
                body_type = 1;
                body_len = content_length;
            }
        }
        if (header_end) {
            if (body_type == 0) break;
            if (raw_request_len-header_size >= body_len) {
                printf("body len: %lld\n", body_len);
                printf("body: '%.*s'\n", (int)body_len, raw_request+header_size);
                break;
            }
        }
        // print buffer which contains the client contents
        memset(buff, 0, MAX);
    }
    free(raw_request);
}

int tcp_socket(in_addr_t addr, in_port_t port)
{
    int sockfd;
    struct sockaddr_in servaddr;

    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd == -1) {
        return -1;
    }

    servaddr.sin_family = AF_INET;
    servaddr.sin_addr.s_addr = htonl(addr);
    servaddr.sin_port = htons(port);

    int opt = 1;
    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt))) {
        return -2;
    }

    if ((bind(sockfd, (struct sockaddr*)&servaddr, sizeof(servaddr))) != 0) {
        return -3;
    }

    return sockfd;
}

// Driver function
int main()
{
    signal(SIGPIPE, SIG_IGN);
    int sockfd, connfd;
    struct sockaddr_in servaddr;

    // socket create and verification
    sockfd = tcp_socket(INADDR_ANY, PORT);
    if (sockfd < 0) {
        printf("tcp_socket() failed\n");
        exit(0);
    }
    else
        printf("Tcp socket sucessfully created..\n");

    // Now server is ready to listen and verification
    if ((listen(sockfd, 5)) != 0) {
        printf("Listen failed...\n");
        exit(0);
    }
    else
        printf("Server listening..\n");

    // Accept the data packet from client and verification
    for (;;) {
        printf("accepting...");
        fflush(stdout);
        connfd = accept(sockfd, NULL, NULL);
        if (connfd < 0) {
            printf("failed\n");
            exit(0);
        }
        else
            printf("ok\n");

        // Function for chatting between client and server
        func(connfd);
        close(connfd);
        printf("done\n");
    }

    // After chatting close the socket
    close(sockfd);
}
