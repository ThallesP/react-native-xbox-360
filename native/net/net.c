#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net-internal.h"
#include "net-tls.h"
#include "net.h"

#define CONNECT_TIMEOUT_MS 10000.0
#define FETCH_TIMEOUT_MS 60000.0
#define CLOSE_TIMEOUT_MS 3000.0
#define RECEIVE_CHUNK_SIZE (64u * 1024)
#define RECEIVE_BUDGET_PER_FRAME (8u * 1024 * 1024)
#define MAX_HEAD_SIZE (64u * 1024)
#define MAX_MESSAGE_SIZE (64u * 1024 * 1024)
#define OPCODE_CONTINUATION 0x0
#define OPCODE_TEXT 0x1
#define OPCODE_BINARY 0x2
#define OPCODE_CLOSE 0x8
#define OPCODE_PING 0x9
#define CLOSE_NORMAL 1000
#define CLOSE_PROTOCOL_ERROR 1002
#define CLOSE_NO_STATUS 1005
#define CLOSE_ABNORMAL 1006

typedef enum {
  CONNECTION_FETCH,
  CONNECTION_WEBSOCKET,
} ConnectionKind;

typedef enum {
  PHASE_RESOLVING,
  PHASE_CONNECTING,
  PHASE_HEAD,
  PHASE_BODY,
  PHASE_OPEN,
  PHASE_CLOSING,
  PHASE_FINISHED,
} ConnectionPhase;

typedef struct Connection Connection;

struct Connection {
  Connection* next;
  uint32_t id;
  ConnectionKind kind;
  ConnectionPhase phase;
  JSValue callback;
  char host[NET_HOST_CAPACITY];
  uint16_t port;
  bool isSecure;
  bool isHeadRequest;
  NetLookup* lookup;
  bool hasAddress;
  uint32_t address;
  int32_t socket;
  TlsSession* tls;
  double deadlineMs;
  ByteBuffer outgoing;
  ByteBuffer incoming;
  char* head;
  HttpBody body;
  ByteBuffer message;
  uint8_t messageOpcode;
  uint16_t closeCode;
};

static JsRuntime* netRuntime;
static Connection* connections;
static uint32_t nextConnectionId = 1;
static uint8_t receiveChunk[RECEIVE_CHUNK_SIZE];

static Connection* connection_find(uint32_t id) {
  for (Connection* connection = connections; connection; connection = connection->next) {
    if (connection->id == id && connection->phase != PHASE_FINISHED) return connection;
  }
  return NULL;
}

static void connection_release(Connection* connection) {
  if (connection->lookup) net_lookup_free(connection->lookup);
  if (connection->socket != NET_SOCKET_INVALID) net_socket_close(connection->socket);
  if (connection->tls) tls_session_close(connection->tls);
  connection->lookup = NULL;
  connection->tls = NULL;
  connection->socket = NET_SOCKET_INVALID;
  connection->phase = PHASE_FINISHED;
}

static void connection_call(Connection* connection, int argumentCount, JSValue* arguments) {
  JSContext* context = js_runtime_context(netRuntime);
  JSValue callback = JS_DupValue(context, connection->callback);
  js_runtime_call(netRuntime, callback, argumentCount, arguments);
  JS_FreeValue(context, callback);
  for (int index = 0; index < argumentCount; index++) JS_FreeValue(context, arguments[index]);
}

static void connection_emit(Connection* connection, const char* type, JSValue data) {
  JSContext* context = js_runtime_context(netRuntime);
  JSValue arguments[2] = {JS_NewString(context, type), data};
  connection_call(connection, 2, arguments);
}

static void websocket_finish(Connection* connection, uint16_t code, const char* reason, uint32_t reasonLength, bool isClean) {
  if (connection->phase == PHASE_FINISHED) return;
  connection_release(connection);
  JSContext* context = js_runtime_context(netRuntime);
  JSValue arguments[4] = {JS_NewString(context, "close"), JS_NewStringLen(context, reason, reasonLength), JS_NewInt32(context, code), JS_NewBool(context, isClean)};
  connection_call(connection, 4, arguments);
}

static void connection_fail(Connection* connection, const char* message) {
  if (connection->phase == PHASE_FINISHED) return;
  JSContext* context = js_runtime_context(netRuntime);
  if (connection->kind == CONNECTION_FETCH) {
    connection_release(connection);
    JSValue arguments[1] = {JS_NewString(context, message)};
    connection_call(connection, 1, arguments);
    return;
  }
  connection_emit(connection, "error", JS_NewString(context, message));
  websocket_finish(connection, CLOSE_ABNORMAL, "", 0, false);
}

static void fetch_complete(Connection* connection) {
  JSContext* context = js_runtime_context(netRuntime);
  connection_release(connection);
  JSValue arguments[3] = {JS_NULL, JS_NewString(context, connection->head), JS_NewStringLen(context, (const char*)connection->body.bytes.bytes, connection->body.bytes.length)};
  connection_call(connection, 3, arguments);
}

static void connection_connect(Connection* connection, uint32_t address, double nowMs) {
  connection->socket = net_socket_connect(address, connection->port);
  if (connection->socket == NET_SOCKET_INVALID) {
    connection_fail(connection, "could not open a socket");
    return;
  }
  connection->phase = PHASE_CONNECTING;
  connection->deadlineMs = nowMs + CONNECT_TIMEOUT_MS;
}

static bool parse_ipv4(const char* text, uint32_t* address) {
  uint32_t parts[4];
  char extra;
  if (sscanf(text, "%u.%u.%u.%u%c", &parts[0], &parts[1], &parts[2], &parts[3], &extra) != 4) return false;
  if (parts[0] > 255 || parts[1] > 255 || parts[2] > 255 || parts[3] > 255) return false;
  *address = parts[0] << 24 | parts[1] << 16 | parts[2] << 8 | parts[3];
  return true;
}

static Connection* connection_create(ConnectionKind kind, const ParsedUrl* url, JSValueConst callback) {
  JSContext* context = js_runtime_context(netRuntime);
  Connection* connection = calloc(1, sizeof(Connection));
  connection->id = nextConnectionId++;
  connection->kind = kind;
  connection->callback = JS_DupValue(context, callback);
  connection->socket = NET_SOCKET_INVALID;
  connection->port = url->port;
  connection->isSecure = url->isSecure;
  strcpy(connection->host, url->host);
  connection->next = connections;
  connections = connection;
  connection->phase = PHASE_RESOLVING;
  connection->deadlineMs = js_runtime_now() + CONNECT_TIMEOUT_MS;
  connection->hasAddress = parse_ipv4(strcmp(url->host, "localhost") == 0 ? "127.0.0.1" : url->host, &connection->address);
  if (!connection->hasAddress) connection->lookup = net_lookup_start(url->host);
  return connection;
}

static bool connection_flush(Connection* connection) {
  if (connection->tls) {
    tls_session_exchange(connection->tls, &connection->outgoing, &connection->incoming, NULL);
    return true;
  }
  uint32_t sent = 0;
  while (sent < connection->outgoing.length) {
    int32_t count = net_socket_send(connection->socket, connection->outgoing.bytes + sent, connection->outgoing.length - sent);
    if (count < 0) return false;
    if (count == 0) break;
    sent += (uint32_t)count;
  }
  buffer_consume(&connection->outgoing, sent);
  return true;
}

static void websocket_send_close(Connection* connection, uint16_t code, const char* reason, uint32_t reasonLength) {
  uint8_t payload[125];
  if (reasonLength > sizeof(payload) - 2) reasonLength = sizeof(payload) - 2;
  payload[0] = (uint8_t)(code >> 8);
  payload[1] = (uint8_t)code;
  memcpy(payload + 2, reason, reasonLength);
  websocket_append_frame(&connection->outgoing, OPCODE_CLOSE, payload, code ? reasonLength + 2 : 0);
  connection->phase = PHASE_CLOSING;
  connection->closeCode = code;
  connection->deadlineMs = js_runtime_now() + CLOSE_TIMEOUT_MS;
}

static void websocket_deliver(Connection* connection, uint8_t opcode, const uint8_t* payload, uint32_t length) {
  JSContext* context = js_runtime_context(netRuntime);
  JSValue data = opcode == OPCODE_TEXT ? JS_NewStringLen(context, (const char*)payload, length) : JS_NewArrayBufferCopy(context, payload, length);
  connection_emit(connection, "message", data);
}

static void websocket_handle_close_frame(Connection* connection, const WebSocketFrame* frame) {
  uint16_t code = frame->payloadLength >= 2 ? (uint16_t)(frame->payload[0] << 8 | frame->payload[1]) : CLOSE_NO_STATUS;
  const char* reason = frame->payloadLength > 2 ? (const char*)frame->payload + 2 : "";
  uint32_t reasonLength = frame->payloadLength > 2 ? frame->payloadLength - 2 : 0;
  if (connection->phase == PHASE_OPEN) {
    websocket_send_close(connection, code == CLOSE_NO_STATUS ? 0 : code, "", 0);
    connection_flush(connection);
  }
  websocket_finish(connection, code, reason, reasonLength, true);
}

static bool websocket_handle_frame(Connection* connection, const WebSocketFrame* frame) {
  if (frame->opcode == OPCODE_CLOSE) {
    websocket_handle_close_frame(connection, frame);
    return false;
  }
  if (frame->opcode == OPCODE_PING) {
    websocket_append_frame(&connection->outgoing, 0xA, frame->payload, frame->payloadLength);
    return true;
  }
  if (frame->opcode != OPCODE_CONTINUATION && frame->opcode != OPCODE_TEXT && frame->opcode != OPCODE_BINARY) return true;
  if (frame->opcode != OPCODE_CONTINUATION && frame->isFinal) {
    websocket_deliver(connection, frame->opcode, frame->payload, frame->payloadLength);
    return true;
  }
  if (frame->opcode != OPCODE_CONTINUATION) {
    connection->message.length = 0;
    connection->messageOpcode = frame->opcode;
  }
  if (connection->message.length + frame->payloadLength > MAX_MESSAGE_SIZE) {
    connection_fail(connection, "a message was too large");
    return false;
  }
  buffer_append(&connection->message, frame->payload, frame->payloadLength);
  if (frame->isFinal) {
    websocket_deliver(connection, connection->messageOpcode, connection->message.bytes, connection->message.length);
    buffer_free(&connection->message);
  }
  return true;
}

static void websocket_read_frames(Connection* connection) {
  uint32_t offset = 0;
  while (connection->phase == PHASE_OPEN || connection->phase == PHASE_CLOSING) {
    WebSocketFrame frame;
    FrameResult result = websocket_parse_frame(connection->incoming.bytes + offset, connection->incoming.length - offset, &frame);
    if (result == FRAME_INCOMPLETE) break;
    if (result == FRAME_INVALID) {
      connection_fail(connection, "the server sent an invalid frame");
      return;
    }
    offset += frame.frameLength;
    if (!websocket_handle_frame(connection, &frame)) return;
  }
  buffer_consume(&connection->incoming, offset);
}

static void connection_read_head(Connection* connection, double nowMs) {
  int32_t headLength = http_head_length(&connection->incoming);
  if (headLength < 0) {
    if (connection->incoming.length > MAX_HEAD_SIZE) connection_fail(connection, "the response head was too large");
    return;
  }
  connection->head = calloc(1, (size_t)headLength - 1);
  memcpy(connection->head, connection->incoming.bytes, (size_t)headLength - 2);
  buffer_consume(&connection->incoming, (uint32_t)headLength);
  int32_t status = http_status(connection->head);
  if (status < 0) {
    connection_fail(connection, "the server did not answer with HTTP");
    return;
  }
  if (connection->kind == CONNECTION_FETCH) {
    http_body_begin(&connection->body, connection->head, status, connection->isHeadRequest);
    connection->phase = PHASE_BODY;
    return;
  }
  if (status != 101) {
    char message[96];
    snprintf(message, sizeof(message), "the server answered the WebSocket upgrade with HTTP %d", (int)status);
    connection_fail(connection, message);
    return;
  }
  char protocol[128] = "";
  http_header(connection->head, "sec-websocket-protocol", protocol, sizeof(protocol));
  connection->phase = PHASE_OPEN;
  connection->deadlineMs = 0;
  connection_emit(connection, "open", JS_NewString(js_runtime_context(netRuntime), protocol));
}

static void connection_read_body(Connection* connection) {
  int32_t used = http_body_read(&connection->body, connection->incoming.bytes, connection->incoming.length);
  if (used < 0) {
    connection_fail(connection, "the response body was malformed");
    return;
  }
  buffer_consume(&connection->incoming, (uint32_t)used);
  if (http_body_is_done(&connection->body)) fetch_complete(connection);
}

static bool connection_receive(Connection* connection) {
  uint32_t total = 0;
  while (total < RECEIVE_BUDGET_PER_FRAME) {
    int32_t count = net_socket_receive(connection->socket, receiveChunk, sizeof(receiveChunk));
    if (count == NET_SOCKET_WOULD_BLOCK) return true;
    if (count <= 0) return false;
    buffer_append(&connection->incoming, receiveChunk, (uint32_t)count);
    total += (uint32_t)count;
  }
  return true;
}

static bool connection_transfer(Connection* connection) {
  if (!connection->tls) {
    if (connection_flush(connection)) return connection_receive(connection);
    connection_fail(connection, "the connection was lost while sending");
    return false;
  }
  char error[TLS_ERROR_CAPACITY];
  TlsState state = tls_session_exchange(connection->tls, &connection->outgoing, &connection->incoming, error);
  if (state == TLS_FAILED) connection_fail(connection, error);
  return state != TLS_CLOSED;
}

static void connection_secure(Connection* connection) {
  connection->tls = tls_session_open(connection->socket, connection->host);
  if (!connection->tls) {
    connection_fail(connection, "the TLS thread could not start");
    return;
  }
  connection->socket = NET_SOCKET_INVALID;
}

static void connection_process(Connection* connection, double nowMs) {
  if (connection->phase == PHASE_HEAD) connection_read_head(connection, nowMs);
  if (connection->phase == PHASE_BODY) connection_read_body(connection);
  if (connection->phase == PHASE_OPEN || connection->phase == PHASE_CLOSING) websocket_read_frames(connection);
}

static void connection_peer_closed(Connection* connection) {
  if (connection->phase == PHASE_BODY && connection->body.framing == BODY_UNTIL_CLOSE) {
    fetch_complete(connection);
    return;
  }
  if (connection->phase == PHASE_CLOSING) {
    websocket_finish(connection, connection->closeCode ? connection->closeCode : CLOSE_NO_STATUS, "", 0, true);
    return;
  }
  connection_fail(connection, "the server closed the connection");
}

static void connection_step(Connection* connection, double nowMs) {
  if (connection->phase == PHASE_RESOLVING && connection->hasAddress) connection_connect(connection, connection->address, nowMs);
  if (connection->phase == PHASE_RESOLVING) {
    uint32_t address = 0;
    NetProgress progress = connection->lookup ? net_lookup_poll(connection->lookup, &address) : NET_FAILED;
    if (progress == NET_PENDING) {
      if (nowMs > connection->deadlineMs) connection_fail(connection, "looking up the host timed out");
      return;
    }
    if (connection->lookup) net_lookup_free(connection->lookup);
    connection->lookup = NULL;
    if (progress == NET_FAILED) {
      connection_fail(connection, "could not find the host");
      return;
    }
    connection_connect(connection, address, nowMs);
  }
  if (connection->phase == PHASE_CONNECTING) {
    NetProgress progress = net_socket_connected(connection->socket);
    if (progress == NET_PENDING) {
      if (nowMs > connection->deadlineMs) connection_fail(connection, "connecting timed out");
      return;
    }
    if (progress == NET_FAILED) {
      connection_fail(connection, "could not connect");
      return;
    }
    connection->phase = PHASE_HEAD;
    connection->deadlineMs = nowMs + (connection->kind == CONNECTION_FETCH ? FETCH_TIMEOUT_MS : CONNECT_TIMEOUT_MS);
    if (connection->isSecure) connection_secure(connection);
  }
  if (connection->phase == PHASE_FINISHED) return;
  bool isOpen = connection_transfer(connection);
  if (connection->phase == PHASE_FINISHED) return;
  connection_process(connection, nowMs);
  if (connection->phase == PHASE_FINISHED) return;
  if (!connection_flush(connection)) {
    connection_fail(connection, "the connection was lost while sending");
    return;
  }
  if (!isOpen) {
    connection_peer_closed(connection);
    return;
  }
  if (connection->deadlineMs && nowMs > connection->deadlineMs) {
    if (connection->phase == PHASE_CLOSING) websocket_finish(connection, connection->closeCode ? connection->closeCode : CLOSE_NO_STATUS, "", 0, false);
    else connection_fail(connection, "the server did not answer in time");
  }
}

static void connection_free(Connection* connection) {
  JS_FreeValue(js_runtime_context(netRuntime), connection->callback);
  buffer_free(&connection->outgoing);
  buffer_free(&connection->incoming);
  buffer_free(&connection->body.bytes);
  buffer_free(&connection->message);
  free(connection->head);
  free(connection);
}

void net_frame(JsRuntime* runtime) {
  if (!connections) return;
  double nowMs = js_runtime_now();
  for (Connection* connection = connections; connection; connection = connection->next) connection_step(connection, nowMs);
  Connection** link = &connections;
  while (*link) {
    Connection* connection = *link;
    if (connection->phase != PHASE_FINISHED) {
      link = &connection->next;
      continue;
    }
    *link = connection->next;
    connection_free(connection);
  }
}

static void append_headers(ByteBuffer* request, JSContext* context, JSValueConst headers) {
  const char* text = JS_ToCString(context, headers);
  if (!text) return;
  buffer_append_text(request, text);
  JS_FreeCString(context, text);
}

static JSValue throw_url_error(JSContext* context, const char* url, const char* error) {
  JSValue result = JS_ThrowTypeError(context, "%s: %s", error, url);
  JS_FreeCString(context, url);
  return result;
}

static JSValue js_fetch(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  const char* method = JS_ToCString(context, argv[0]);
  const char* url = JS_ToCString(context, argv[1]);
  ParsedUrl parsed;
  const char* error = http_parse_url(url, &parsed);
  if (error) {
    JS_FreeCString(context, method);
    return throw_url_error(context, url, error);
  }
  size_t bodyLength = 0;
  const char* body = JS_IsString(argv[3]) ? JS_ToCStringLen(context, &bodyLength, argv[3]) : NULL;
  Connection* connection = connection_create(CONNECTION_FETCH, &parsed, argv[4]);
  connection->isHeadRequest = strcmp(method, "HEAD") == 0;
  http_append_request_line(&connection->outgoing, method, &parsed);
  append_headers(&connection->outgoing, context, argv[2]);
  char length[48];
  snprintf(length, sizeof(length), "Content-Length: %u\r\n", (unsigned)bodyLength);
  if (body || strcmp(method, "POST") == 0 || strcmp(method, "PUT") == 0 || strcmp(method, "PATCH") == 0) buffer_append_text(&connection->outgoing, length);
  buffer_append_text(&connection->outgoing, "Accept-Encoding: identity\r\nConnection: close\r\n\r\n");
  if (body) buffer_append(&connection->outgoing, body, (uint32_t)bodyLength);
  JS_FreeCString(context, body);
  JS_FreeCString(context, method);
  JS_FreeCString(context, url);
  return JS_NewUint32(context, connection->id);
}

static JSValue js_web_socket_open(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  const char* url = JS_ToCString(context, argv[0]);
  ParsedUrl parsed;
  const char* error = http_parse_url(url, &parsed);
  if (error) return throw_url_error(context, url, error);
  Connection* connection = connection_create(CONNECTION_WEBSOCKET, &parsed, argv[3]);
  char key[25];
  websocket_make_key(key);
  http_append_request_line(&connection->outgoing, "GET", &parsed);
  buffer_append_text(&connection->outgoing, "Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: ");
  buffer_append_text(&connection->outgoing, key);
  buffer_append_text(&connection->outgoing, "\r\n");
  const char* protocols = JS_ToCString(context, argv[1]);
  if (protocols && protocols[0]) {
    buffer_append_text(&connection->outgoing, "Sec-WebSocket-Protocol: ");
    buffer_append_text(&connection->outgoing, protocols);
    buffer_append_text(&connection->outgoing, "\r\n");
  }
  JS_FreeCString(context, protocols);
  append_headers(&connection->outgoing, context, argv[2]);
  buffer_append_text(&connection->outgoing, "\r\n");
  JS_FreeCString(context, url);
  return JS_NewUint32(context, connection->id);
}

static Connection* connection_from_argument(JSContext* context, JSValueConst value) {
  uint32_t id = 0;
  JS_ToUint32(context, &id, value);
  return connection_find(id);
}

static JSValue js_web_socket_send(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  Connection* connection = connection_from_argument(context, argv[0]);
  if (!connection || connection->phase != PHASE_OPEN) return JS_FALSE;
  if (JS_IsString(argv[1])) {
    size_t length = 0;
    const char* text = JS_ToCStringLen(context, &length, argv[1]);
    websocket_append_frame(&connection->outgoing, OPCODE_TEXT, (const uint8_t*)text, (uint32_t)length);
    JS_FreeCString(context, text);
  } else {
    size_t length = 0;
    uint8_t* bytes = JS_GetArrayBuffer(context, &length, argv[1]);
    if (!bytes) return JS_EXCEPTION;
    websocket_append_frame(&connection->outgoing, OPCODE_BINARY, bytes, (uint32_t)length);
  }
  return JS_TRUE;
}

static JSValue js_web_socket_close(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  Connection* connection = connection_from_argument(context, argv[0]);
  if (!connection || connection->phase != PHASE_OPEN) return JS_UNDEFINED;
  uint32_t code = CLOSE_NORMAL;
  JS_ToUint32(context, &code, argv[1]);
  size_t reasonLength = 0;
  const char* reason = JS_ToCStringLen(context, &reasonLength, argv[2]);
  websocket_send_close(connection, (uint16_t)code, reason ? reason : "", (uint32_t)reasonLength);
  JS_FreeCString(context, reason);
  return JS_UNDEFINED;
}

static JSValue js_cancel(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  Connection* connection = connection_from_argument(context, argv[0]);
  if (connection) connection_release(connection);
  return JS_UNDEFINED;
}

void net_install(JsRuntime* runtime, NetOptions options) {
  netRuntime = runtime;
  tls_configure(options.rootCertificates, options.rootCertificatesLength, options.buildUnixTime);
  js_runtime_register_function(runtime, "__net", "fetch", js_fetch, 5);
  js_runtime_register_function(runtime, "__net", "cancel", js_cancel, 1);
  js_runtime_register_function(runtime, "__net", "webSocketOpen", js_web_socket_open, 4);
  js_runtime_register_function(runtime, "__net", "webSocketSend", js_web_socket_send, 2);
  js_runtime_register_function(runtime, "__net", "webSocketClose", js_web_socket_close, 3);
}
