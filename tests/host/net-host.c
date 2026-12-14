#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "js-runtime.h"
#include "net.h"

static char* read_file(const char* path, long* size) {
  FILE* file = fopen(path, "rb");
  if (!file) {
    fprintf(stderr, "missing %s\n", path);
    exit(1);
  }
  fseek(file, 0, SEEK_END);
  *size = ftell(file);
  fseek(file, 0, SEEK_SET);
  char* bytes = malloc(*size + 1);
  fread(bytes, 1, *size, file);
  bytes[*size] = 0;
  fclose(file);
  return bytes;
}

static int exitCode = -1;

static JSValue js_finish(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  JS_ToInt32(context, &exitCode, argv[0]);
  return JS_UNDEFINED;
}

int main(int argc, char** argv) {
  long size = 0;
  char* bundle = read_file(argv[1], &size);
  long rootCertificatesLength = 0;
  char* rootCertificates = read_file(argv[2], &rootCertificatesLength);
  int64_t buildUnixTime = atoll(argv[3]);
  double timeoutMs = 60000;
  JsRuntime* runtime = js_runtime_create((JsRuntimeOptions){256u * 1024 * 1024, 1024u * 1024});
  net_install(runtime, (NetOptions){(const uint8_t*)rootCertificates, (uint32_t)rootCertificatesLength, buildUnixTime});
  js_runtime_register_function(runtime, "__test", "finish", js_finish, 1);
  bool hasEvaluated = js_runtime_eval(runtime, bundle, size, "net-test.js");
  free(bundle);
  if (!hasEvaluated) return 2;
  double startMs = js_runtime_now();
  struct timespec frame = {0, 16 * 1000 * 1000};
  while (exitCode < 0 && js_runtime_now() - startMs < timeoutMs) {
    net_frame(runtime);
    js_runtime_tick(runtime, js_runtime_now());
    nanosleep(&frame, NULL);
  }
  if (exitCode < 0) printf("timed out\n");
  return exitCode < 0 ? 3 : exitCode;
}
