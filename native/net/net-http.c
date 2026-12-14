#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "net-internal.h"

static bool starts_with(const char* text, const char* prefix) {
  return strncmp(text, prefix, strlen(prefix)) == 0;
}

const char* http_parse_url(const char* url, ParsedUrl* parsed) {
  *parsed = (ParsedUrl){0};
  const char* rest = url;
  if (starts_with(url, "https://") || starts_with(url, "wss://")) parsed->isSecure = true;
  else if (!starts_with(url, "http://") && !starts_with(url, "ws://")) return "only http, https, ws and wss URLs are supported";
  rest = strstr(url, "//") + 2;
  parsed->port = parsed->isSecure ? 443 : 80;
  uint32_t hostLength = (uint32_t)strcspn(rest, ":/?#");
  if (hostLength == 0 || hostLength >= NET_HOST_CAPACITY || rest[0] == '[') return "the URL has no valid host";
  memcpy(parsed->host, rest, hostLength);
  rest += hostLength;
  if (*rest == ':') {
    char* end;
    long port = strtol(rest + 1, &end, 10);
    if (end == rest + 1 || port <= 0 || port > 65535) return "the URL has an invalid port";
    parsed->port = (uint16_t)port;
    rest = end;
  }
  parsed->target = rest;
  return NULL;
}

void http_append_request_line(ByteBuffer* request, const char* method, const ParsedUrl* url) {
  buffer_append_text(request, method);
  buffer_append_text(request, " ");
  uint32_t targetLength = (uint32_t)strcspn(url->target, "#");
  if (url->target[0] != '/') buffer_append_text(request, "/");
  buffer_append(request, url->target, targetLength);
  buffer_append_text(request, " HTTP/1.1\r\nHost: ");
  buffer_append_text(request, url->host);
  if (url->port != (url->isSecure ? 443 : 80)) {
    char port[8];
    snprintf(port, sizeof(port), ":%u", url->port);
    buffer_append_text(request, port);
  }
  buffer_append_text(request, "\r\n");
}

int32_t http_head_length(const ByteBuffer* incoming) {
  for (uint32_t index = 0; index + 3 < incoming->length; index++) {
    if (memcmp(incoming->bytes + index, "\r\n\r\n", 4) == 0) return (int32_t)(index + 4);
  }
  return -1;
}

int32_t http_status(const char* head) {
  if (!starts_with(head, "HTTP/1.")) return -1;
  const char* space = strchr(head, ' ');
  return space ? (int32_t)strtol(space + 1, NULL, 10) : -1;
}

bool http_header(const char* head, const char* name, char* value, uint32_t capacity) {
  size_t nameLength = strlen(name);
  for (const char* line = strstr(head, "\r\n"); line; line = strstr(line + 2, "\r\n")) {
    const char* start = line + 2;
    if (strncasecmp(start, name, nameLength) != 0 || start[nameLength] != ':') continue;
    const char* text = start + nameLength + 1;
    while (*text == ' ' || *text == '\t') text++;
    uint32_t length = (uint32_t)strcspn(text, "\r\n");
    while (length && (text[length - 1] == ' ' || text[length - 1] == '\t')) length--;
    if (length >= capacity) length = capacity - 1;
    memcpy(value, text, length);
    value[length] = 0;
    return true;
  }
  return false;
}

static bool header_contains(const char* head, const char* name, const char* token) {
  char value[256];
  if (!http_header(head, name, value, sizeof(value))) return false;
  for (char* letter = value; *letter; letter++) *letter = (char)tolower(*letter);
  return strstr(value, token) != NULL;
}

void http_body_begin(HttpBody* body, const char* head, int32_t status, bool isHeadRequest) {
  char length[32];
  *body = (HttpBody){0};
  if (isHeadRequest || status == 204 || status == 304 || (status >= 100 && status < 200)) {
    body->framing = BODY_NONE;
  } else if (header_contains(head, "transfer-encoding", "chunked")) {
    body->framing = BODY_CHUNKED;
    body->chunkState = CHUNK_SIZE;
  } else if (http_header(head, "content-length", length, sizeof(length))) {
    body->framing = BODY_LENGTH;
    body->remaining = (uint32_t)strtoul(length, NULL, 10);
  } else {
    body->framing = BODY_UNTIL_CLOSE;
  }
}

static int32_t line_length(const uint8_t* bytes, uint32_t length) {
  for (uint32_t index = 0; index + 1 < length; index++) {
    if (bytes[index] == '\r' && bytes[index + 1] == '\n') return (int32_t)index;
  }
  return -1;
}

static int32_t read_chunked(HttpBody* body, const uint8_t* bytes, uint32_t length) {
  uint32_t used = 0;
  while (used < length && body->chunkState != CHUNK_DONE) {
    const uint8_t* rest = bytes + used;
    uint32_t restLength = length - used;
    if (body->chunkState == CHUNK_DATA) {
      uint32_t take = restLength < body->remaining ? restLength : body->remaining;
      buffer_append(&body->bytes, rest, take);
      body->remaining -= take;
      used += take;
      if (body->remaining == 0) body->chunkState = CHUNK_DATA_END;
      continue;
    }
    int32_t lineLength = line_length(rest, restLength);
    if (lineLength < 0) break;
    used += (uint32_t)lineLength + 2;
    if (body->chunkState == CHUNK_DATA_END) {
      if (lineLength != 0) return -1;
      body->chunkState = CHUNK_SIZE;
    } else if (body->chunkState == CHUNK_SIZE) {
      char* end;
      body->remaining = (uint32_t)strtoul((const char*)rest, &end, 16);
      if (end == (const char*)rest) return -1;
      body->chunkState = body->remaining ? CHUNK_DATA : CHUNK_TRAILER;
    } else if (lineLength == 0) {
      body->chunkState = CHUNK_DONE;
    }
  }
  return (int32_t)used;
}

int32_t http_body_read(HttpBody* body, const uint8_t* bytes, uint32_t length) {
  if (body->framing == BODY_CHUNKED) return read_chunked(body, bytes, length);
  if (body->framing == BODY_NONE) return 0;
  uint32_t take = length;
  if (body->framing == BODY_LENGTH && take > body->remaining) take = body->remaining;
  buffer_append(&body->bytes, bytes, take);
  if (body->framing == BODY_LENGTH) body->remaining -= take;
  return (int32_t)take;
}

bool http_body_is_done(const HttpBody* body) {
  if (body->framing == BODY_NONE) return true;
  if (body->framing == BODY_LENGTH) return body->remaining == 0;
  return body->framing == BODY_CHUNKED && body->chunkState == CHUNK_DONE;
}
