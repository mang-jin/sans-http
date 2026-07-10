#include "sans_http.h"

#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>

bool sans_sv_eq_cstr(struct sans_string_view sv, const char *cstr)
{
  size_t cstr_len = strlen(cstr);
  if (sv.len != cstr_len) return false;
  return memcmp(sv.ptr, cstr, sv.len)==0;
}

static bool sans__strntoll(const char *s, size_t len, long long *out)
{
  long long res = 0;
  for (size_t i = 0; i < len; ++i) {
    if (s[i] > '9' || '0' > s[i])
      return false;
    res += (s[i] - '0')*(10*(len-i-1)+(len-1==i));
  }
  *out = res;
  return true;
}

int sans_server(struct sans_server *server, const char *host, int port)
{
  int sockfd;
  struct sockaddr_in servaddr = {0};

  sockfd = socket(AF_INET, SOCK_STREAM, 0);
  if (sockfd == -1) {
    return 1;
  }

  servaddr.sin_family = AF_INET;
  servaddr.sin_addr.s_addr = inet_addr(host);
  servaddr.sin_port = htons(port);

  int opt = 1;
  if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt))) {
    return 2;
  }

  if ((bind(sockfd, (struct sockaddr*)&servaddr, sizeof(servaddr))) != 0) {
    return 3;
  }

  *server = (struct sans_server){0};
  server->fd = sockfd;
  return 0;
}

void sans_close(struct sans_server *server)
{
  close(server->fd);
}

int sans_listen(struct sans_server *server)
{
  return listen(server->fd, 5);
}

static int sans__accept(struct sans_server *server)
{
  int connfd = accept(server->fd, NULL, NULL);
  if (connfd < 0) return 1;
  if (server->conns_cnt+1<MAX_CONNS) {
    struct sans_connection *conn = &server->conns[server->conns_cnt++];
    conn->state = SANS_READING_HEADER;
    conn->fd = connfd;
    conn->buf_len = 0;
    conn->parse_ptr = conn->buf;
  }
  return 0;
}

// 얘가 파싱 다 해먹는 거 같은데
static char *token_until(const char *source, size_t source_len, const char c, struct sans_string_view *view)
{
  const char *target_ptr = memchr(source, c, source_len);
  if (!target_ptr) return NULL;
  view->ptr=source;
  view->len=target_ptr-source;
  return (char *)target_ptr;
}

// 흠... crlf 찾기 말고 다른 좋은 방법을 모르곘다!!!!
static char *token_until_crlf(const char *source, size_t source_len, struct sans_string_view *view)
{
  for (size_t i = 0; i <= source_len-2; ++i) {
    if (source[i]=='\r' && source[i+1]=='\n') {
      view->ptr = source;
      view->len = i;
      return (char *)source+i;
    }
  }
  return NULL;
}

// pico에서 훔쳐온 아이디어 ㅋ
static bool sans__is_complete(const char *source, size_t source_len)
{
  if (source_len<2) return false;
  for (size_t i = 0; i <= source_len-4; ++i) {
    if (source[i]=='\r' &&
      source[i+1]=='\n' &&
      source[i+2]=='\r' &&
      source[i+3]=='\n') {
      return true;
    }
  }
  return false;
}

// ptr는 source 내부를 가리키는 포인터
// -2는 아직 요청 다 안 옴
// -1은 형식 부적절
// 0 이상은 얼마만큼 파싱했는지
// 다른거 뜨는건 대체 뭐냐
static int sans__parse(struct sans_request *req, const char *source, size_t source_len, const char **ptr)
{
  if (!sans__is_complete(source, source_len)) return -2;

  struct sans_string_view method, path, version;
  const char *current = *ptr;
  const char *source_end = source+source_len;

  // ========== request line ========== //
  #define CHECK(len) do { if (current==NULL) return -1; current += len; if (current >= source+source_len) return -1; } while(0)
  current = token_until(current, source_end-current, ' ', &method);
  CHECK(1);
  current = token_until(current, source_end-current, ' ', &path);
  CHECK(1);
  current = token_until_crlf(current, source_end-current, &version);
  CHECK(2);
  #undef CHECK

  // ========== headers ========== //
  size_t header_cnt = 0;
  while (1) {
    struct sans_string_view key, value, header_line;
    char *header_line_end  = token_until_crlf(current, source_end-current, &header_line);
    if (header_line_end==NULL) return -1;
    if (header_line_end >= source+source_len) return -1;
    current = header_line_end+2; // crlf 넘기기
    if (header_line.len==0) break;

    value.ptr = token_until(header_line.ptr, header_line.len, ':', &key);
    if (value.ptr == NULL) return -1;
    value.ptr+=1;
    value.len = header_line_end-value.ptr;

    // 문자열 트림 으;;; 더러워;;;
    while (value.len>0 && (*value.ptr==' ' || *value.ptr=='\t')) { value.ptr++; value.len--; };
    while (value.len>0 && (value.ptr[value.len-1]==' ' || value.ptr[value.len-1]=='\t')) { value.len--; };

    req->headers[header_cnt++] = (struct sans_header){ .key = key, .value = value }; 
    if (header_cnt >= MAX_HEADERS) break;

  }
  req->header_cnt = header_cnt;

  *ptr = current;
  req->method = method;
  req->path = path;
  req->version = version;

  return current-source;
}

// TODO: HTTP 스펙상 대소문자 상관이 없어서 key 찾을때 대소문자 무시해야 함.
struct sans_header *sans_find_header(struct sans_header *headers, const char *target, size_t header_count)
{
  size_t target_len = strlen(target);
  for (size_t i = 0; i < header_count; ++i) {
    if (target_len != headers[i].key.len) continue;
    if (memcmp(headers[i].key.ptr, target, target_len)==0)
      return &headers[i];
  }
  return NULL;
}

static int sans__write(struct sans_connection *conn, const void *buf, size_t buf_len)
{
  const char *ptr = buf;
  const char *end = ptr+buf_len;
  size_t len = buf_len;
  while (ptr<end) {
    ssize_t n = write(conn->fd, ptr, len);
    if (n<=0) return 1;
    ptr+=n;
    len-=n;
  }
  return 0;
}

void sans_send(struct sans_connection *conn, int status, const char *mime, size_t mime_len, const char *body, size_t body_len)
{
  int n = snprintf(NULL, 0,
    "HTTP/1.1 %d OK\r\n"
    "Content-Type: %.*s; charset=utf-8\r\n"
    "Content-Length: %zu\r\n"
    "Connection: close\r\n"
    "\r\n"
    "%.*s",
    status, (int)mime_len, mime, body_len, (int)body_len, body
  );
  char *buf = malloc(n);
  snprintf(buf, n,
    "HTTP/1.1 %d OK\r\n"
    "Content-Type: %.*s; charset=utf-8\r\n"
    "Content-Length: %zu\r\n"
    "Connection: close\r\n"
    "\r\n"
    "%.*s",
    status, (int)mime_len, mime, body_len, (int)body_len, body
  );
  sans__write(conn, buf, n);
}

// 0 - working. 1 - done. 2 - disconnected
static int sans__read(struct sans_connection *conn, struct sans_request *req)
{
  char buf[80] = {0};
  // 이거 여기서 계속 반복하면 안될거 같은데
  req->conn = conn;
  req->has_body = false;

  int header_size = 0;

  switch (conn->state) {
  case SANS_READING_HEADER: {
    ssize_t n = read(conn->fd, buf, sizeof(buf));
    if (n == 0) return 2;
    if (conn->buf_len+n<BUF_MAX) {
      memcpy(conn->buf+conn->buf_len, buf, n);
      conn->buf_len+=n;
    }
    if ((header_size = sans__parse(req, conn->buf, conn->buf_len, &conn->parse_ptr))>=0) {
      printf("%.*s %.*s %.*s\n", SV_ARG(req->method), SV_ARG(req->path), SV_ARG(req->version));
      struct sans_header *content_length_h = sans_find_header(req->headers, "Content-Length", req->header_cnt);
      if (content_length_h) {
        long long content_length = 0;
        bool ok = sans__strntoll(content_length_h->value.ptr, content_length_h->value.len, &content_length);
        if (ok) {
          req->body.ptr = conn->buf+header_size;
          req->body.len = content_length;
          conn->state = SANS_READING_BODY;
          return 0;
        }
      }
      return 1;
    }
  } break;
  case SANS_READING_BODY: {
    if (conn->buf_len-header_size >= req->body.len) {
      req->has_body = true; // 너만 없었어도 inline if문 가능했는데!!!
      return 1;
    }
    // printf("'%.*s'\n", SV_ARG(req->body));
    ssize_t n = read(conn->fd, buf, sizeof(buf));
    if (n == 0) return 2;
    if (conn->buf_len+n<BUF_MAX) {
      memcpy(conn->buf+conn->buf_len, buf, n);
      conn->buf_len+=n;
    }
  } break;
  // 이건 왜 만들었을까?
  case SANS_READY:
    break;
  }
  return 0;
}

size_t sans_poll(struct sans_server *server, struct sans_request *reqs, size_t req_size)
{
  sans__accept(server);
  size_t req_cnt = 0;
  for (size_t i = server->conns_cnt; i-- > 0;) {
    printf("client(%d) connected\n", server->conns[i].fd);
    for (;;) {
      switch (sans__read(&server->conns[i], reqs+req_cnt)) {
      case 1:
        goto done;
      case 2:
        goto disconnected;
      }
    }
    disconnected:
      server->conns[i] = server->conns[server->conns_cnt-1];
      server->conns_cnt--;
      printf("client(%d) disconnected\n", server->conns[i].fd);
      continue;
    done:
      req_cnt++;
      if (req_cnt >= req_size) break;
  }
  return req_cnt;
}
