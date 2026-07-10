#ifndef YWHTTP_H
#define YWHTTP_H
#include "ywstr.h"

typedef struct {
    int fd;
    size_t buf_size;
    ywstr buf;
    // char buf[1024];
} ywhttp_context;

typedef void (*ywhttp_route_cb)(int);
typedef struct {
    char method[64];
    char route[64];
} ywhttp_req;
void ywhttp_route(const char *path, ywhttp_route_cb cb);
void ywhttp_not_found(ywhttp_route_cb cb);

int ywhttp_listen(int fd);

#define YWHTTP_IMPLEMENTATION
#ifdef YWHTTP_IMPLEMENTATION
#include <sys/socket.h>
#include <sys/epoll.h>
#include <unistd.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#define YWHTTP_CONTEXT_CAP 1024
static ywhttp_context contexts[YWHTTP_CONTEXT_CAP] = {0};
static int ctx_cnt;

#define ROUTE_MAP_CAP 10007
static ywhttp_route_cb route_map[ROUTE_MAP_CAP] = {0};
static ywhttp_route_cb not_found_route = NULL;

static unsigned long hash_djb2(const char *str)
{
    unsigned long hash = 5381;
    int c;

    while ((c=*str++)) {
        hash = ((hash << 5) + hash) + c;
    }

    return hash;
}
#define ht(t,k) (t)[hash_djb2(k)%ROUTE_MAP_CAP]

void ywhttp_route(const char *path, ywhttp_route_cb cb)
{
    ht(route_map, path) = cb;
}
void ywhttp_not_found(ywhttp_route_cb cb)
{
    not_found_route = cb;
}
// caution: this CHANGES req_src
static void parse_request(const char *req_src, ywhttp_req *req)
{
    sscanf(req_src, "%[^ ] %[^ ]", req->method, req->route);
}
int ywhttp_listen(int sockfd)
{
    int flags = fcntl(sockfd, F_GETFL, 0);
    fcntl(sockfd, F_SETFL, flags | O_NONBLOCK);

    struct epoll_event events[50];
    ctx_cnt = 1;
    int epfd=epoll_create1(0);

    struct epoll_event ev;
    ev.events = EPOLLIN;
    ev.data.fd = 0;
    contexts[0]=(ywhttp_context) {
        .fd = sockfd,
        .buf_size = 0,
        .buf = NULL,
    };

    if (epoll_ctl(epfd, EPOLL_CTL_ADD, sockfd, &ev) == -1) {
        perror("epoll_ctl: fd");
        close(epfd);
        return 1;
    }

    while (1) {
        int event_cnt = epoll_wait(epfd, events, 50, -1);

        if (event_cnt==-1) {
            perror("epoll_wait");
            break;
        }

        for (int i = 0; i < event_cnt; ++i) {
            int ctxid = events[i].data.fd;

            if (ctxid==0) {
                int connfd = accept(sockfd, NULL, NULL);
                fcntl(connfd, F_SETFL, O_NONBLOCK);
                struct epoll_event ev;
                ev.events = EPOLLIN;
                int idx = ctx_cnt++;
                ev.data.fd = idx;
                contexts[idx] = (ywhttp_context) {
                    .fd = connfd,
                    .buf_size = 0,
                    .buf = ywstrnew(""),
                };
                if (epoll_ctl(epfd, EPOLL_CTL_ADD, connfd, &ev) == -1) {
                    perror("epoll_ctl: connfd");
                    close(epfd);
                    return 1;
                }
            } else if (events[i].events & EPOLLIN) {
                ywhttp_context *ctx = contexts+ctxid;
                int connfd = ctx->fd;
                char buff[80]={0};
                ssize_t nbytes = recv(connfd, buff, sizeof(buff), 0);
                if (nbytes<1) {
                    if (epoll_ctl(epfd, EPOLL_CTL_DEL, connfd, NULL) == -1) {
                        perror("epoll_ctl: connfd");
                        close(epfd);
                        return 1;
                    }
                    close(connfd);
                    continue;
                }
                ywstrcatlen(ctx->buf, buff, nbytes);
                ctx->buf_size+=nbytes;
                // find '\r\n\r\n' in request buffer -> this means the request is over
                if (ywstrlen(ctx->buf) >= 4) {
                    for (size_t i = 0; i <= ywstrlen(ctx->buf)-4; ++i) {
                        if (
                            ctx->buf[i]=='\r' &&
                            ctx->buf[i+1]=='\n' &&
                            ctx->buf[i+2]=='\r' &&
                            ctx->buf[i+3]=='\n'
                        ) {
                            ywhttp_req req = {0};
                            parse_request(ctx->buf, &req);
                            char buf[128];
                            sprintf(buf, "%s %s", req.method, req.route);
                            ywhttp_route_cb cb = ht(route_map, buf);
                            if (cb != NULL) {
                                cb(connfd);
                            } else {
                                not_found_route(connfd);
                            }
                            ywstrclear(ctx->buf);
                            break;
                        }
                    }
                }
            }
        }
    }
    return 0;
}

static size_t get_http_date(char *buffer, size_t buf_size)
{
    time_t raw_time;
    struct tm *time_info;

    time(&raw_time);
    time_info = gmtime(&raw_time);

    return strftime(buffer, buf_size, "Date: %a, %d %b %Y %H:%M:%S GMT\r\n", time_info);
}

#define YWHTTP_OK_HEAD "HTTP/1.1 200 OK\r\n"

enum content_type_t { HTML, JSON };

static ssize_t _send_response(enum content_type_t content_type, int fd, void *buf, size_t nbytes)
{
    char buff[1024];
    char *ptr = buff;

    strcpy(ptr, YWHTTP_OK_HEAD);
    ptr+=sizeof(YWHTTP_OK_HEAD)-1;

    ssize_t n = get_http_date(ptr, 1024-sizeof(YWHTTP_OK_HEAD));
    ptr+=n;

    int body_n = sprintf(
        ptr,
        "Connection: close\r\n"
        "Accept-Ranges: bytes\r\n"
        "Content-Length: %zu\r\n"
        "Content-Type: %s\r\n"
        "\r\n%s"
        ,
        nbytes,
        content_type == HTML ? "text/html" : "application/json",
        buf
    );
    ptr+=body_n;

    return write(fd, buff, ptr-buff);
}

#define ywhttp_send_response(content_type, fd, buf) _send_response(content_type, fd, buf, strlen(buf))
#define ywhttp_send_html(fd,buf) ywhttp_send_response(HTML,fd,buf)

#endif
#endif // YWHTTP_H
