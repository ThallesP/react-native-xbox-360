#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "js-runtime.h"
#include "net-socket.h"

#define NET_HOST_CAPACITY 256

typedef struct {
  uint8_t* bytes;
  uint32_t length;
  uint32_t capacity;
} ByteBuffer;

typedef struct {
  bool isSecure;
  char host[NET_HOST_CAPACITY];
  uint16_t port;
  const char* target;
} ParsedUrl;

typedef enum {
  BODY_NONE,
  BODY_LENGTH,
  BODY_CHUNKED,
  BODY_UNTIL_CLOSE,
} BodyFraming;

typedef enum {
  CHUNK_SIZE,
  CHUNK_DATA,
  CHUNK_DATA_END,
  CHUNK_TRAILER,
  CHUNK_DONE,
} ChunkState;

typedef struct {
  BodyFraming framing;
  ChunkState chunkState;
  uint32_t remaining;
  ByteBuffer bytes;
} HttpBody;

typedef enum {
  FRAME_INCOMPLETE,
  FRAME_READY,
  FRAME_INVALID,
} FrameResult;

typedef struct {
  bool isFinal;
  uint8_t opcode;
  const uint8_t* payload;
  uint32_t payloadLength;
  uint32_t frameLength;
} WebSocketFrame;

void buffer_append(ByteBuffer* buffer, const void* bytes, uint32_t length);
void buffer_append_text(ByteBuffer* buffer, const char* text);
void buffer_consume(ByteBuffer* buffer, uint32_t length);
void buffer_move(ByteBuffer* target, ByteBuffer* source);
void buffer_free(ByteBuffer* buffer);

const char* http_parse_url(const char* url, ParsedUrl* parsed);
void http_append_request_line(ByteBuffer* request, const char* method, const ParsedUrl* url);
int32_t http_head_length(const ByteBuffer* incoming);
int32_t http_status(const char* head);
bool http_header(const char* head, const char* name, char* value, uint32_t capacity);
void http_body_begin(HttpBody* body, const char* head, int32_t status, bool isHeadRequest);
int32_t http_body_read(HttpBody* body, const uint8_t* bytes, uint32_t length);
bool http_body_is_done(const HttpBody* body);

uint32_t net_random(void);
void websocket_make_key(char* key);
void websocket_append_frame(ByteBuffer* outgoing, uint8_t opcode, const uint8_t* payload, uint32_t length);
FrameResult websocket_parse_frame(const uint8_t* bytes, uint32_t length, WebSocketFrame* frame);
