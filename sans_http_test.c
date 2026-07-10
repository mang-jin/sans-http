#include <stdio.h>
#include "sans_http.h"

int main()
{
    struct sans_server server;
    int create_server_err = sans_server(&server, "127.0.0.1", 8080);
    if (create_server_err) {
        perror("sans_server()");
        return 1;
    }
    int run_err = sans_listen(&server);
    if (run_err!=0) {
        perror("sans_listen()");
        return 1;
    }
    struct sans_request reqs[50];
    for (;;) {
        size_t n = sans_poll(&server, reqs, 50);
        for (size_t i = 0; i < n; ++i) {
            struct sans_request *req = &reqs[i];
            if (sans_sv_eq_cstr(req->method, "GET")) {
                sans_send(reqs[i].conn, 200, SEND_ARG("text/html"), SEND_ARG("<h1>김단우 바보</h1>"));
            }
            else if (sans_sv_eq_cstr(req->method, "POST")) {
                sans_send(reqs[i].conn, 200, SEND_ARG("text/html"), SEND_ARG("<h1>김단우 바보</h1>"));
            }
        }
    }
    sans_close(&server);
    return 0;
}
