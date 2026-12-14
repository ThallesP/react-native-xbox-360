#pragma once

#include "net-internal.h"

#define TLS_ERROR_CAPACITY 128

typedef struct TlsSession TlsSession;

typedef enum {
  TLS_HANDSHAKING,
  TLS_OPEN,
  TLS_CLOSED,
  TLS_FAILED,
} TlsState;

void tls_configure(const uint8_t* rootCertificates, uint32_t rootCertificatesLength, int64_t buildUnixTime);
TlsSession* tls_session_open(int32_t socket, const char* host);
TlsState tls_session_exchange(TlsSession* session, ByteBuffer* outgoing, ByteBuffer* incoming, char* error);
void tls_session_close(TlsSession* session);
