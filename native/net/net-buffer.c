#include <stdlib.h>
#include <string.h>
#include "net-internal.h"

void buffer_append(ByteBuffer* buffer, const void* bytes, uint32_t length) {
  if (length == 0) return;
  if (buffer->length + length > buffer->capacity) {
    uint32_t capacity = buffer->capacity ? buffer->capacity : 1024;
    while (capacity < buffer->length + length) capacity *= 2;
    buffer->bytes = realloc(buffer->bytes, capacity);
    buffer->capacity = capacity;
  }
  memcpy(buffer->bytes + buffer->length, bytes, length);
  buffer->length += length;
}

void buffer_append_text(ByteBuffer* buffer, const char* text) {
  buffer_append(buffer, text, (uint32_t)strlen(text));
}

void buffer_consume(ByteBuffer* buffer, uint32_t length) {
  if (length >= buffer->length) {
    buffer->length = 0;
    return;
  }
  memmove(buffer->bytes, buffer->bytes + length, buffer->length - length);
  buffer->length -= length;
}

void buffer_move(ByteBuffer* target, ByteBuffer* source) {
  if (target->length == 0) {
    ByteBuffer emptied = *target;
    *target = *source;
    *source = emptied;
    return;
  }
  buffer_append(target, source->bytes, source->length);
  source->length = 0;
}

void buffer_free(ByteBuffer* buffer) {
  free(buffer->bytes);
  *buffer = (ByteBuffer){0};
}
