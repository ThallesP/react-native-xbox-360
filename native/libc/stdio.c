#include "stdio_impl.h"
#include "xbox.h"

#undef stdout
#undef stderr

typedef struct {
  char text[400];
  size_t length;
} DebugLine;

static void debug_line_flush(DebugLine* line) {
  if (!line->length) return;
  line->text[line->length] = 0;
  line->length = 0;
  DbgPrint("%s\n", line->text);
}

static void debug_line_append(DebugLine* line, const unsigned char* bytes, size_t length) {
  for (size_t index = 0; index < length; index++) {
    if (bytes[index] == '\n') {
      debug_line_flush(line);
      continue;
    }
    line->text[line->length++] = bytes[index];
    if (line->length == sizeof line->text - 1) debug_line_flush(line);
  }
}

static size_t debug_write(FILE* file, const unsigned char* bytes, size_t length) {
  DebugLine* line = file->cookie;
  debug_line_append(line, file->wbase, file->wpos - file->wbase);
  debug_line_append(line, bytes, length);
  if (!length) debug_line_flush(line);
  file->wend = file->buf + file->buf_size;
  file->wpos = file->wbase = file->buf;
  return length;
}

static DebugLine outputLine;
static DebugLine errorLine;
static unsigned char outputBuffer[BUFSIZ + UNGET];
static unsigned char errorBuffer[BUFSIZ + UNGET];

hidden FILE __stdout_FILE = {
  .buf = outputBuffer + UNGET,
  .buf_size = sizeof outputBuffer - UNGET,
  .fd = 1,
  .flags = F_PERM | F_NORD,
  .lbf = '\n',
  .write = debug_write,
  .cookie = &outputLine,
};

hidden FILE __stderr_FILE = {
  .buf = errorBuffer + UNGET,
  .buf_size = sizeof errorBuffer - UNGET,
  .fd = 2,
  .flags = F_PERM | F_NORD,
  .lbf = '\n',
  .write = debug_write,
  .cookie = &errorLine,
};

FILE* const stdout = &__stdout_FILE;
FILE* const stderr = &__stderr_FILE;
FILE* volatile __stdout_used = &__stdout_FILE;
FILE* volatile __stderr_used = &__stderr_FILE;
