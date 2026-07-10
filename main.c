#include "ywhttp.h"

// void home()
// {

// }

// void hello()
// {

// }

int main()
{
    struct ywhttp_server server;
    // ywhttp_get(&server, "/", home);
    // ywhttp_get(&server, "/hello", hello);
    ywhttp_listen(&server, "127.0.0.1", 8080);
    return 0;
}
