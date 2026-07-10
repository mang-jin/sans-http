#ifndef PARSE_H
#define PARSE_H

#include <stdlib.h>

typedef struct header Header;
typedef struct request_line Request;

typedef enum parse_error {
    PARSE_ERROR_NONE,
    PARSE_ERROR_PUSH_HEADER_FAILED,
    PARSE_ERROR_HEADER_MALFORMED,
} ParseError;

enum parse_error parse_header(const char *source, const char *source_end, struct request_line *req);

#endif // PARSE_H
