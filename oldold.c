#include <stdio.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h> // read(), write(), close()

#define YWHTTP_IMPLEMENTATION
#include "http.h"

#define PORT 8080

void home(int connfd)
{
    ywhttp_send_html(connfd, "<h1>Home</h1>");
}

int main()
{
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd == -1) {
        printf("socket creation failed...\n");
        exit(EXIT_FAILURE);
    }
    else printf("Socket successfully created..\n");

	int opt_val = 1;
	setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt_val, sizeof(opt_val));

    struct sockaddr_in servaddr = {0};
    servaddr.sin_family = AF_INET;
    servaddr.sin_addr.s_addr = htonl(INADDR_ANY);
    servaddr.sin_port = htons(PORT);

    if (bind(sockfd, (struct sockaddr*)&servaddr, sizeof(servaddr)) != 0) {
        printf("socket bind failed...\n");
        exit(EXIT_FAILURE);
    } else printf("Socket successfully binded..\n");

    if (listen(sockfd, 5) != 0) {
        printf("listen failed...\n");
        exit(EXIT_FAILURE);
    } else printf("Server listening..\n");

	ywhttp_route("GET /", home);
	ywhttp_listen(sockfd);

    close(sockfd);
    return 0;
}
