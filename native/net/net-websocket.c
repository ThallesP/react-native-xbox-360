#include <string.h>
#include "net-internal.h"
#include "net-platform.h"

#define MAX_FRAME_PAYLOAD (64u * 1024 * 1024)

static const char BASE64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static uint32_t randomState;

uint32_t net_random(void) {
  if (!randomState) net_random_bytes((uint8_t*)&randomState, sizeof(randomState));
  if (!randomState) randomState = (uint32_t)(uint64_t)(js_runtime_now() * 1000.0) | 1;
  randomState ^= randomState << 13;
  randomState ^= randomState >> 17;
  randomState ^= randomState << 5;
  return randomState;
}

void websocket_make_key(char* key) {
  uint8_t bytes[18];
  for (uint32_t index = 0; index < 16; index++) bytes[index] = (uint8_t)net_random();
  bytes[16] = 0;
  bytes[17] = 0;
  for (uint32_t group = 0; group < 6; group++) {
    uint32_t value = (uint32_t)bytes[group * 3] << 16 | (uint32_t)bytes[group * 3 + 1] << 8 | bytes[group * 3 + 2];
    for (uint32_t digit = 0; digit < 4; digit++) key[group * 4 + digit] = BASE64[(value >> (18 - digit * 6)) & 0x3F];
  }
  key[22] = '=';
  key[23] = '=';
  key[24] = 0;
}

void websocket_append_frame(ByteBuffer* outgoing, uint8_t opcode, const uint8_t* payload, uint32_t length) {
  uint8_t header[14];
  uint32_t headerLength = 2;
  header[0] = 0x80 | opcode;
  if (length < 126) {
    header[1] = 0x80 | (uint8_t)length;
  } else if (length <= 0xFFFF) {
    header[1] = 0x80 | 126;
    header[2] = (uint8_t)(length >> 8);
    header[3] = (uint8_t)length;
    headerLength = 4;
  } else {
    header[1] = 0x80 | 127;
    memset(header + 2, 0, 4);
    header[6] = (uint8_t)(length >> 24);
    header[7] = (uint8_t)(length >> 16);
    header[8] = (uint8_t)(length >> 8);
    header[9] = (uint8_t)length;
    headerLength = 10;
  }
  uint32_t mask = net_random();
  uint8_t maskBytes[4] = {(uint8_t)(mask >> 24), (uint8_t)(mask >> 16), (uint8_t)(mask >> 8), (uint8_t)mask};
  memcpy(header + headerLength, maskBytes, 4);
  buffer_append(outgoing, header, headerLength + 4);
  uint32_t start = outgoing->length;
  buffer_append(outgoing, payload, length);
  for (uint32_t index = 0; index < length; index++) outgoing->bytes[start + index] ^= maskBytes[index & 3];
}

FrameResult websocket_parse_frame(const uint8_t* bytes, uint32_t length, WebSocketFrame* frame) {
  if (length < 2) return FRAME_INCOMPLETE;
  bool isMasked = (bytes[1] & 0x80) != 0;
  uint64_t payloadLength = bytes[1] & 0x7F;
  uint32_t headerLength = 2;
  if (payloadLength == 126) {
    if (length < 4) return FRAME_INCOMPLETE;
    payloadLength = (uint32_t)bytes[2] << 8 | bytes[3];
    headerLength = 4;
  } else if (payloadLength == 127) {
    if (length < 10) return FRAME_INCOMPLETE;
    payloadLength = 0;
    for (uint32_t index = 2; index < 10; index++) payloadLength = payloadLength << 8 | bytes[index];
    headerLength = 10;
  }
  if (payloadLength > MAX_FRAME_PAYLOAD || isMasked) return FRAME_INVALID;
  if (length < headerLength + payloadLength) return FRAME_INCOMPLETE;
  frame->isFinal = (bytes[0] & 0x80) != 0;
  frame->opcode = bytes[0] & 0x0F;
  frame->payload = bytes + headerLength;
  frame->payloadLength = (uint32_t)payloadLength;
  frame->frameLength = headerLength + (uint32_t)payloadLength;
  return FRAME_READY;
}
