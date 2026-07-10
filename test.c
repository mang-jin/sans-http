#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "parse.h"

struct expected_header {
    const char *key;
    const char *value;
};

static int sv_eq_cstr(struct string_view v, const char *s)
{
    size_t len = strlen(s);

    return v.len == len &&
           memcmp(v.ptr, s, len) == 0;
}

static void run_case(
    const char *name,
    const char *source,
    enum parse_err expected_ret,
    const char *method,
    const char *path,
    const char *version,
    const struct expected_header *expected_headers,
    size_t expected_header_count)
{
    struct request_line req = {0};

    struct header headers[16];
    size_t header_count = 16;

    enum parse_err ret =
        parse_header(
            &req,
            source,
            strlen(source),
            headers,
            &header_count);

    printf("[%s] ", name);

    if (ret != expected_ret) {
        printf("FAIL (return=%d expected=%d)\n",
            ret,
            expected_ret);
        return;
    }

    if (ret != PARSE_ERR_NONE) {
        puts("OK");
        return;
    }

    if (!sv_eq_cstr(req.method, method)) {
        puts("FAIL (method)");
        return;
    }

    if (!sv_eq_cstr(req.path, path)) {
        puts("FAIL (path)");
        return;
    }

    if (!sv_eq_cstr(req.version, version)) {
        puts("FAIL (version)");
        return;
    }

    if (header_count != expected_header_count) {
        printf("FAIL (header_count=%zu expected=%zu)\n",
            header_count,
            expected_header_count);
        return;
    }

    for (size_t i = 0; i < header_count; i++) {

        if (!sv_eq_cstr(headers[i].key,
                        expected_headers[i].key)) {
            printf("FAIL (header %zu key)\n", i);
            return;
        }

        if (!sv_eq_cstr(headers[i].value,
                        expected_headers[i].value)) {
            printf("FAIL (header %zu value)\n", i);
            return;
        }
    }

    puts("OK");
}

int main(void)
{
    run_case(
        "empty_headers",
        "GET / HTTP/1.1\r\n"
        "\r\n",
        PARSE_ERR_NONE,
        "GET",
        "/",
        "HTTP/1.1",
        NULL,
        0);

    {
        struct expected_header headers[] = {
            {"Host", "example.com"},
        };

        run_case(
            "one_header",
            "GET / HTTP/1.1\r\n"
            "Host: example.com\r\n"
            "\r\n",
            PARSE_ERR_NONE,
            "GET",
            "/",
            "HTTP/1.1",
            headers,
            1);
    }

    {
        struct expected_header headers[] = {
            {"Host", "example.com"},
            {"Content-Length", "123"},
            {"Connection", "keep-alive"},
        };

        run_case(
            "multiple_headers",
            "POST /api HTTP/1.1\r\n"
            "Host: example.com\r\n"
            "Content-Length: 123\r\n"
            "Connection: keep-alive\r\n"
            "\r\n",
            PARSE_ERR_NONE,
            "POST",
            "/api",
            "HTTP/1.1",
            headers,
            3);
    }

    {
        struct expected_header headers[] = {
            {"Host", "example.com"},
        };

        run_case(
            "trim_spaces",
            "GET / HTTP/1.1\r\n"
            "Host:     example.com      \r\n"
            "\r\n",
            PARSE_ERR_NONE,
            "GET",
            "/",
            "HTTP/1.1",
            headers,
            1);
    }

    {
        struct expected_header headers[] = {
            {"Authorization", ""},
        };

        run_case(
            "empty_value",
            "GET / HTTP/1.1\r\n"
            "Authorization:\r\n"
            "\r\n",
            PARSE_ERR_NONE,
            "GET",
            "/",
            "HTTP/1.1",
            headers,
            1);
    }

    run_case(
        "missing_colon",
        "GET / HTTP/1.1\r\n"
        "Host example.com\r\n"
        "\r\n",
        PARSE_ERR_HEADER_MALFORMED,
        NULL,
        NULL,
        NULL,
        NULL,
        0);

    run_case(
        "empty_header_name",
        "GET / HTTP/1.1\r\n"
        ": value\r\n"
        "\r\n",
        PARSE_ERR_HEADER_MALFORMED,
        NULL,
        NULL,
        NULL,
        NULL,
        0);

    run_case(
        "missing_header_end",
        "GET / HTTP/1.1\r\n"
        "Host: example.com\r\n",
        PARSE_ERR_HEADER_MALFORMED,
        NULL,
        NULL,
        NULL,
        NULL,
        0);

    run_case(
        "missing_version",
        "GET /\r\n\r\n",
        PARSE_ERR_HEADER_MALFORMED,
        NULL,
        NULL,
        NULL,
        NULL,
        0);

    {
        struct expected_header headers[] = {
            {"Host", "example.com"},
        };

        run_case(
            "tab_trim",
            "GET / HTTP/1.1\r\n"
            "Host:\t\texample.com\t\t\r\n"
            "\r\n",
            PARSE_ERR_NONE,
            "GET",
            "/",
            "HTTP/1.1",
            headers,
            1);
    }

    puts("\nAll tests executed.");

    return 0;
}
