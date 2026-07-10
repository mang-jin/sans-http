#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "parse.h"

void sv_print(struct string_view view)
{
    printf("'%.*s'", (int)view.len, view.ptr);
}

static void *memstr(const void *haystack, size_t haystacklen,
             const void *needle, size_t needlelen);

static char *token_until(const char *source, size_t source_len, const char *target, size_t target_len, struct string_view *view)
{
    const char* target_ptr = memstr(source, source_len, target, target_len);
    if (!target_ptr) return NULL;
    view->ptr=source;
    view->len=target_ptr-source;
    return (char *)target_ptr;
}

// 이거는 `parse_header` 안에서만 쓰세요... `parse_header` 안에서만 접근 가능한 변수들에 접근 중...
#define NEXT_TOKEN(tok, view) \
do { \
    current = token_until(current,source_end-current, (tok), sizeof(tok)-1, (view)); \
    if (!current) return PARSE_ERR_HEADER_MALFORMED; \
    current+=sizeof(tok)-1; \
    if (current >= source_end) return PARSE_ERR_HEADER_MALFORMED; \
} while(0)

// TODO: HTTP 스펙상 대소문자 상관이 없어서 key 찾을때 대소문자 무시해야 함.
struct header *find_header(struct header *headers, const char *target, size_t header_count)
{
    size_t target_len = strlen(target);
    for (int i = 0; i < header_count; ++i) {
        if (target_len != headers[i].key.len) continue;
        if (memcmp(headers[i].key.ptr, target, target_len)==0)
            return &headers[i];
    }
    return NULL;
}

enum parse_err parse_header(
    struct request_line *line,
    const char *source, size_t source_len,
    struct header *headers, size_t *header_count,
    size_t *header_size)
{
    const char* header_end = memstr(source, source_len, "\r\n\r\n", 4);
    if (!header_end) return PARSE_ERR_HEADER_MALFORMED;

    const char *source_end = source+source_len; // 역참조 하지 마세요.... 그거 UB야
    const char *current = source;

    // =================== request line =================== //
    struct string_view method, path, version;

    NEXT_TOKEN(" ", &method);
    NEXT_TOKEN(" ", &path);
    NEXT_TOKEN("\r\n", &version);

    // =================== headers =================== //
    size_t header_idx = 0;
    while (current < header_end && header_idx < *header_count) {
        struct string_view key, value;

        NEXT_TOKEN(":", &key);
        NEXT_TOKEN("\r\n", &value);

        if (key.len == 0) return PARSE_ERR_HEADER_MALFORMED;

        while (value.len>0 && (*value.ptr==' ' || *value.ptr=='\t')) { value.ptr++; value.len--; };
        while (value.len>0 && (value.ptr[value.len-1]==' ' || value.ptr[value.len-1]=='\t')) { value.len--; };

        headers[header_idx++] = (struct header){ .key=key, .value=value };
    }
    *header_count = header_idx;

    // =================== store parsed data =================== //
    if (method.len == 0) return PARSE_ERR_HEADER_MALFORMED;
    if (path.len == 0) return PARSE_ERR_HEADER_MALFORMED;
    if (version.len == 0) return PARSE_ERR_HEADER_MALFORMED;
    line->method = method;
    line->path = path;
    line->version = version;

    *header_size = (header_end+4)-source;
    return PARSE_ERR_NONE;
}

static void *memstr(const void *haystack, size_t haystacklen,
             const void *needle, size_t needlelen)
{
    if (needlelen == 0) return (void*)haystack;
    if (haystacklen < needlelen) return NULL;
    for (const char *p = haystack; p <= (const char*)haystack+haystacklen-needlelen; ++p) {
        if (memcmp(p,needle,needlelen) == 0)
            return (void *)p;
    }
    return NULL;
}

bool strntoll(const char *s, size_t len, long long *out)
{
    long long res = 0;
    for (int i = 0; i < len; ++i) {
        if (s[i] > '9' || '0' > s[i])
            return false;
        res += (s[i] - '0')*(10*(len-i-1)+(len-1==i));
    }
    *out = res;
    return true;
}
