#pragma once

#include "js-runtime.h"

typedef struct {
  const uint8_t* rootCertificates;
  uint32_t rootCertificatesLength;
  int64_t buildUnixTime;
} NetOptions;

void net_install(JsRuntime* runtime, NetOptions options);
void net_frame(JsRuntime* runtime);
