#include "parse.h"

#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <stdlib.h>
#include <assert.h>

typedef struct string_view {
    const char *ptr;
    size_t len;
} StringView;

struct header {
    struct string_view key;
    struct string_view value;
    struct string_view body;
};

struct request {
    struct string_view method;
    struct string_view path;
    struct string_view version;
    struct header *headers;
    size_t header_count;
};

static bool sv_eq(struct string_view *a, struct string_view *b)
{
    if (a->len != b->len) {
        return false;
    } else {
        return memcmp(a->ptr, b->ptr, a->len) == 0;
    }
}
static void sv_trim(struct string_view *view)
{
    while (view->len > 0 && isspace((unsigned char)*view->ptr)) { view->ptr++; view->len--; }
    while (view->len > 0 && isspace((unsigned char)view->ptr[view->len-1])) view->len--;
}
static struct string_view sv_from_parts(const char *str, size_t len)
{
    struct string_view view = {0};
    view.ptr = str;
    view.len = len;
    return view;
}
static struct string_view sv_from_cstr(const char *cstr)
{
    struct string_view view = {0};
    view.ptr = cstr;
    view.len = strlen(cstr);
    return view;
}

static int parse_token(const char *ptr, const char *delim, struct string_view *view)
{
    assert(ptr != NULL);
    assert(delim != NULL);
    assert(view != NULL);

    const char *end = strstr(ptr, delim);
    if (!end) return -1;
    view->ptr = ptr;
    view->len = end-ptr;
    return 0;
}

static int parse_request_line(const char *ptr, struct request_line *req, const char **next)
{
    assert(ptr != NULL);
    assert(req != NULL);
    assert(next != NULL);

    const char *endline = strstr(ptr,"\r\n");
    if (endline == NULL) return 3;

    if (parse_token(ptr, " ", &req->method)) return -1;
    ptr+=req->method.len+1; // 1은 공백까지 뛰어넘으려고

    if (parse_token(ptr, " ", &req->path)) return -2;
    ptr+=req->path.len+1; // 1은 공백까지 뛰어넘으려고

    if (parse_token(ptr, "\r\n", &req->version)) return -3;
    ptr+=req->version.len+2; // 2는 \r\n까지 뛰어넘으려고

    *next = endline+2;
    return 0;
}

static int parse_header_line(const char *ptr, const char **next, struct header *header)
{
    assert(ptr != NULL);
    assert(next != NULL);
    assert(header != NULL);

    const char *endline = strstr(ptr,"\r\n");
    if (endline == NULL) return 3;

    struct string_view key = {0};
    int err = parse_token(ptr, ":", &key);
    if (err) return 1;
    if (key.len==0) return 2;

    struct string_view value = sv_from_parts(ptr+key.len+1, endline-(ptr+key.len+1));
    sv_trim(&value);

    header->key = key;
    header->value = value;

    *next = endline+2;
    return 0;
}

static int push_header(struct request_line *req, struct header header)
{
    assert(req != NULL);

    req->header_count++;
    struct header *headers = realloc(req->headers, req->header_count*sizeof(struct header));
    if (!headers) {
        return 1;
    }
    req->headers = headers;
    req->headers[req->header_count-1] = header;
    return 0;
}
static bool find_header(struct request_line *req, const char *header_name, const char **ptr, size_t *len)
{
    assert(req != NULL);
    assert(header_name != NULL);
    assert(ptr != NULL);
    assert(len != NULL);

    size_t name_len = strlen(header_name);
    for (int i = 0; i < req->header_count; ++i) {
        if (req->headers[i].key.len==name_len &&
            memcmp(req->headers[i].key.ptr, header_name, name_len) == 0) {
                *ptr = req->headers[i].value.ptr;
                *len = req->headers[i].value.len;
                return true;
        }
    }
    return false;
}

enum parse_error parse_header(const char *source, const char *source_end, struct request_line *req)
{
    assert(source != NULL);
    assert(req != NULL);

    const char *current = source;
    int parse_req_err = parse_request_line(current, req, &current);
    if (parse_req_err) {
        return PARSE_ERROR_HEADER_MALFORMED;
    }

    req->headers=NULL;
    req->header_count=0;
    while (current<source_end) {
        struct header header;
        int parse_header_err = parse_header_line(current, &current, &header);
        if (parse_header_err) {
            return PARSE_ERROR_HEADER_MALFORMED;
        }
        int push_err = push_header(req, header);
        if (push_err) {
            return PARSE_ERROR_PUSH_HEADER_FAILED;
        }
    }

    return PARSE_ERROR_NONE;
}

void request_free(struct request_line *req)
{
    free(req->headers);
}

int main()
{
    const char *source =
        "GET /index.html HTTP/1.1\r\n"
        "Host: example.com\r\n"
        "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64)\r\n"
        "Accept: text/html,application/json\r\n"
        "Content-Length: 2\r\n"
        "Accept-Language: ko-KR,ko;q=0.9\r\n"
        "Authorization: Bearer <token>\r\n"
        "\r\n"
        "67";
    struct request_line req = {0};
    int err = parse_header(source, strstr(source, "\r\n\r\n"), &req);
    if (err!=PARSE_ERROR_NONE) {
        printf("parse failed: %d", err);
        return err;
    }

    printf("req.method='%.*s'\n", (int)req.method.len, req.method.ptr);
    printf("req.path='%.*s'\n", (int)req.path.len, req.path.ptr);
    printf("req.version='%.*s'\n", (int)req.version.len, req.version.ptr);
    printf("\n");
    for (int i = 0; i < req.header_count; ++i) {
        struct header header = req.headers[i];
        printf("'%.*s' = ", (int)header.key.len, header.key.ptr);
        printf("'%.*s'\n", (int)header.value.len, header.value.ptr);
    }
    const char *ptr;
    size_t len;
    int ok = find_header(&req, "Content-Length", &ptr, &len);
    if (!ok) return 0; // 오류는 아니고 그냥 body 없는거
    char *tmp = strndup(ptr,len);
    long content_length = strtol(tmp, NULL, 10); free(tmp);
    printf("%ld\n", content_length);
    // struct string_view body = sv_from_parts(header_end+4, content_length);
    // printf("'%.*s'\n", (int)body.len, body.ptr);
    request_free(&req);
    return 0;
}
