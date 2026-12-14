#include <stdlib.h>
#include <string.h>
#include "net-internal.h"
#include "net-platform.h"
#include "net-xam.h"

#define DNS_PORT 53
#define RESOLVER_COUNT 2
#define ANSWER_TIMEOUT_MS 2000.0
#define HEADER_LENGTH 12
#define MAX_NAME_LENGTH 253
#define MAX_LABEL_LENGTH 63
#define QUERY_CAPACITY (HEADER_LENGTH + MAX_NAME_LENGTH + 2 + 4)
#define RESPONSE_CAPACITY 1232
#define FLAG_RECURSION_DESIRED 0x01
#define FLAG_RESPONSE 0x80
#define RESPONSE_CODE_MASK 0x0F
#define COMPRESSION_MASK 0xC0
#define TYPE_A 1
#define CLASS_INTERNET 1

static const uint32_t resolvers[RESOLVER_COUNT] = {0x7F000035, 0x01010101};

struct EmulatorLookup {
  char host[MAX_NAME_LENGTH + 1];
  uint16_t id;
  uint32_t resolverIndex;
  int32_t socket;
  double deadlineMs;
};

static uint32_t read_u16(const uint8_t* bytes) {
  return (uint32_t)bytes[0] << 8 | bytes[1];
}

static uint32_t write_query(uint8_t* query, uint16_t id, const char* host) {
  size_t hostLength = strlen(host);
  if (hostLength == 0 || hostLength > MAX_NAME_LENGTH) return 0;
  memset(query, 0, HEADER_LENGTH);
  query[0] = (uint8_t)(id >> 8);
  query[1] = (uint8_t)id;
  query[2] = FLAG_RECURSION_DESIRED;
  query[5] = 1;
  uint32_t length = HEADER_LENGTH;
  for (const char* label = host; *label;) {
    size_t labelLength = strcspn(label, ".");
    if (labelLength == 0 || labelLength > MAX_LABEL_LENGTH) return 0;
    query[length++] = (uint8_t)labelLength;
    memcpy(query + length, label, labelLength);
    length += (uint32_t)labelLength;
    label += labelLength;
    if (*label == '.') label++;
  }
  const uint8_t tail[5] = {0, 0, TYPE_A, 0, CLASS_INTERNET};
  memcpy(query + length, tail, sizeof(tail));
  return length + sizeof(tail);
}

static uint32_t skip_name(const uint8_t* bytes, uint32_t length, uint32_t offset) {
  while (offset < length) {
    uint8_t labelLength = bytes[offset];
    if ((labelLength & COMPRESSION_MASK) == COMPRESSION_MASK) return offset + 2 <= length ? offset + 2 : 0;
    if (labelLength & COMPRESSION_MASK) return 0;
    offset += 1 + labelLength;
    if (labelLength == 0) return offset;
  }
  return 0;
}

static bool read_answer(const uint8_t* bytes, uint32_t length, uint16_t id, uint32_t* address) {
  if (length < HEADER_LENGTH || read_u16(bytes) != id) return false;
  if (!(bytes[2] & FLAG_RESPONSE) || (bytes[3] & RESPONSE_CODE_MASK)) return false;
  uint32_t questionCount = read_u16(bytes + 4);
  uint32_t answerCount = read_u16(bytes + 6);
  uint32_t offset = HEADER_LENGTH;
  for (uint32_t index = 0; index < questionCount; index++) {
    offset = skip_name(bytes, length, offset);
    if (offset == 0 || offset + 4 > length) return false;
    offset += 4;
  }
  for (uint32_t index = 0; index < answerCount; index++) {
    offset = skip_name(bytes, length, offset);
    if (offset == 0 || offset + 10 > length) return false;
    uint32_t type = read_u16(bytes + offset);
    uint32_t class = read_u16(bytes + offset + 2);
    uint32_t dataLength = read_u16(bytes + offset + 8);
    offset += 10;
    if (offset + dataLength > length) return false;
    if (type == TYPE_A && class == CLASS_INTERNET && dataLength == 4) {
      *address = (uint32_t)bytes[offset] << 24 | (uint32_t)bytes[offset + 1] << 16 | (uint32_t)bytes[offset + 2] << 8 | bytes[offset + 3];
      return true;
    }
    offset += dataLength;
  }
  return false;
}

static void ask_resolver(EmulatorLookup* lookup) {
  uint8_t query[QUERY_CAPACITY];
  uint32_t queryLength = write_query(query, lookup->id, lookup->host);
  lookup->deadlineMs = js_runtime_now() + ANSWER_TIMEOUT_MS;
  lookup->socket = queryLength ? net_socket_open(SOCK_DGRAM, IPPROTO_UDP, resolvers[lookup->resolverIndex], DNS_PORT) : NET_SOCKET_INVALID;
  if (lookup->socket != NET_SOCKET_INVALID) net_socket_send(lookup->socket, query, queryLength);
}

static void close_resolver(EmulatorLookup* lookup) {
  if (lookup->socket != NET_SOCKET_INVALID) net_socket_close(lookup->socket);
  lookup->socket = NET_SOCKET_INVALID;
}

EmulatorLookup* emulator_lookup_start(const char* host) {
  EmulatorLookup* lookup = calloc(1, sizeof(EmulatorLookup));
  strncpy(lookup->host, host, MAX_NAME_LENGTH);
  net_random_bytes((uint8_t*)&lookup->id, sizeof(lookup->id));
  ask_resolver(lookup);
  return lookup;
}

NetProgress emulator_lookup_poll(EmulatorLookup* lookup, uint32_t* address) {
  uint8_t response[RESPONSE_CAPACITY];
  int32_t length = lookup->socket == NET_SOCKET_INVALID ? NET_SOCKET_INVALID : net_socket_receive(lookup->socket, response, sizeof(response));
  if (length > 0 && read_answer(response, (uint32_t)length, lookup->id, address)) return NET_READY;
  if (length == NET_SOCKET_WOULD_BLOCK && js_runtime_now() < lookup->deadlineMs) return NET_PENDING;
  close_resolver(lookup);
  if (++lookup->resolverIndex == RESOLVER_COUNT) return NET_FAILED;
  ask_resolver(lookup);
  return NET_PENDING;
}

void emulator_lookup_free(EmulatorLookup* lookup) {
  close_resolver(lookup);
  free(lookup);
}
