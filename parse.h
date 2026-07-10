#ifndef YWHTTP_PARSE_H
#define YWHTTP_PARSE_H

#include <stddef.h>

typedef struct string_view {
    const char *ptr;
    size_t len;
} StringView;

typedef struct header {
    struct string_view key;
    struct string_view value;
} Header;

typedef struct request_line {
    struct string_view method;
    struct string_view path;
    struct string_view version;
} RequestLine;

typedef enum parse_err {
    PARSE_ERR_NONE,
    PARSE_ERR_HEADER_MALFORMED,
} ParseErr;

void sv_print(struct string_view view);
enum parse_err parse_header(
    struct request_line *line,
    const char *source, size_t source_len,
    struct header *headers, size_t *header_count,
    size_t *header_size);
struct header *find_header(struct header *headers, const char *target, size_t header_count);
bool strntoll(const char *s, size_t len, long long *out);

#endif
