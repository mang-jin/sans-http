#ifndef SANS_HTTP_H
#define SANS_HTTP_H

#include <stdlib.h>
#include <stdbool.h>

#define MAX_HEADERS 32
#define MAX_CONNS 1024
#define BUF_MAX 1024

#define SV_ARG(view) (int) (view).len, (view).ptr
typedef struct sans_string_view {
    const char *ptr;
    size_t len;
} SANS_StringView;

typedef struct sans_header {
    struct sans_string_view key;
    struct sans_string_view value;
} SANS_Header;

typedef struct sans_connection {
    int fd;
    char buf[BUF_MAX];
    size_t buf_len;
    enum {
        SANS_READING_HEADER,
        SANS_READING_BODY,
        SANS_READY,
    } state;
    const char *parse_ptr;
} SANS_Connection;

typedef struct sans_request {
    struct sans_connection *conn;

    struct sans_string_view method;
    struct sans_string_view path;
    struct sans_string_view version;
    struct sans_header headers[MAX_HEADERS];
    size_t header_cnt;

    struct sans_string_view body;
    bool has_body;
} SANS_Request;

typedef struct sans_server {
    int fd;
    struct sans_connection conns[MAX_CONNS];
    size_t conns_cnt;
} SANS_Server;

int sans_server(struct sans_server *server, const char *host, int port);
void sans_close(struct sans_server *server);
int sans_listen(struct sans_server *server);
size_t sans_poll(struct sans_server *server, struct sans_request *reqs, size_t req_size);
void sans_send(struct sans_connection *conn, int status, const char *mime, size_t mime_len, const char *body, size_t body_len);
bool sans_sv_eq_cstr(struct sans_string_view sv, const char *cstr);

#define SEND_ARG(data) (data), (sizeof(data)-1)

#endif // SANS_HTTP_H
