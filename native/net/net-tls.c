#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "mbedtls/platform.h"
#include "mbedtls/platform_time.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "net-platform.h"
#include "net-tls.h"
#include "psa/crypto.h"

#define RECORD_SIZE 16384
#define RECEIVED_LIMIT (8u * 1024 * 1024)
#define CLOSE_FLUSH_RECORDS 64
#define BUSY_SLEEP_MICROSECONDS 1000
#define IDLE_SLEEP_MICROSECONDS 20000

struct TlsSession {
  TlsSession* next;
  int32_t socket;
  char host[NET_HOST_CAPACITY];
  TlsState state;
  bool isAbandoned;
  ByteBuffer toSend;
  ByteBuffer received;
  char error[TLS_ERROR_CAPACITY];
  bool isSetUp;
  mbedtls_ssl_context ssl;
  ByteBuffer sending;
  uint32_t sentLength;
  uint32_t certificateProblems;
  double startedMs;
  double handshakeBusyMs;
};

typedef struct {
  uint32_t problem;
  const char* message;
} CertificateProblem;

static const CertificateProblem certificateProblems[] = {
  {MBEDTLS_X509_BADCERT_NOT_TRUSTED, "the server's certificate is not signed by a trusted authority"},
  {MBEDTLS_X509_BADCERT_CN_MISMATCH, "the server's certificate is for a different host name"},
  {MBEDTLS_X509_BADCERT_EXPIRED, "the server's certificate has expired, or this console's clock is ahead"},
};

static const char* const applicationProtocols[] = {"http/1.1", NULL};

static NetLock tlsLock;
static TlsSession* sessions;
static bool isThreadStarted;
static const uint8_t* rootBytes;
static uint32_t rootLength;
static int64_t buildTime;
static mbedtls_ssl_config config;
static mbedtls_x509_crt roots;
static const char* setupError;
static uint8_t plainChunk[RECORD_SIZE];

int mbedtls_platform_get_entropy(psa_driver_get_entropy_flags_t flags, size_t* estimateBits, unsigned char* output, size_t outputSize) {
  if (flags != PSA_DRIVER_GET_ENTROPY_FLAGS_NONE) return PSA_ERROR_NOT_SUPPORTED;
  if (!net_random_bytes(output, (uint32_t)outputSize)) return PSA_ERROR_INSUFFICIENT_ENTROPY;
  *estimateBits = outputSize * 8;
  return 0;
}

mbedtls_ms_time_t mbedtls_ms_time(void) {
  return (mbedtls_ms_time_t)js_runtime_now();
}

struct tm* mbedtls_platform_gmtime_r(const mbedtls_time_t* time, struct tm* fields) {
  return gmtime_r(time, fields);
}

static mbedtls_time_t tls_time(mbedtls_time_t* result) {
  int64_t now = net_unix_time();
  if (now < buildTime) now = buildTime;
  if (result) *result = (mbedtls_time_t)now;
  return (mbedtls_time_t)now;
}

static uint32_t certificate_length(const uint8_t* bytes, uint32_t available) {
  if (available < 4 || bytes[0] != 0x30 || bytes[1] != 0x82) return 0;
  uint32_t length = 4 + ((uint32_t)bytes[2] << 8 | bytes[3]);
  return length <= available ? length : 0;
}

static const char* setup(void) {
  double startMs = js_runtime_now();
  mbedtls_platform_set_time(tls_time);
  if (psa_crypto_init() != PSA_SUCCESS) return "this console has no random numbers for TLS";
  mbedtls_x509_crt_init(&roots);
  uint32_t offset = 0;
  uint32_t rootCount = 0;
  for (uint32_t length; (length = certificate_length(rootBytes + offset, rootLength - offset)) != 0; offset += length) {
    if (mbedtls_x509_crt_parse_der_nocopy(&roots, rootBytes + offset, length) == 0) rootCount++;
  }
  char line[96];
  snprintf(line, sizeof(line), "TLS trusts %u root certificates, loaded in %.0f ms", (unsigned)rootCount, js_runtime_now() - startMs);
  net_log(line);
  mbedtls_ssl_config_init(&config);
  if (mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT) != 0) return "TLS could not start";
  mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
  mbedtls_ssl_conf_ca_chain(&config, &roots, NULL);
  mbedtls_ssl_conf_alpn_protocols(&config, applicationProtocols);
  return NULL;
}

static int socket_send(void* context, const unsigned char* bytes, size_t length) {
  TlsSession* session = context;
  int32_t sent = net_socket_send(session->socket, bytes, (uint32_t)length);
  if (sent > 0) return sent;
  return sent == 0 ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_SSL_CONN_EOF;
}

static int socket_receive(void* context, unsigned char* bytes, size_t capacity) {
  TlsSession* session = context;
  int32_t received = net_socket_receive(session->socket, bytes, (uint32_t)capacity);
  if (received == NET_SOCKET_WOULD_BLOCK) return MBEDTLS_ERR_SSL_WANT_READ;
  return received >= 0 ? received : MBEDTLS_ERR_SSL_CONN_EOF;
}

static int verify_certificate(void* context, mbedtls_x509_crt* certificate, int depth, uint32_t* problems) {
  TlsSession* session = context;
  *problems &= ~(uint32_t)MBEDTLS_X509_BADCERT_FUTURE;
  session->certificateProblems |= *problems;
  return 0;
}

static void session_finish(TlsSession* session, TlsState state, const char* error) {
  net_lock_enter(&tlsLock);
  snprintf(session->error, TLS_ERROR_CAPACITY, "%s", error);
  session->state = state;
  net_lock_leave(&tlsLock);
}

static bool is_waiting(int result) {
  return result == MBEDTLS_ERR_SSL_WANT_READ || result == MBEDTLS_ERR_SSL_WANT_WRITE;
}

static void session_fail_handshake(TlsSession* session, int result) {
  for (uint32_t index = 0; index < sizeof(certificateProblems) / sizeof(certificateProblems[0]); index++) {
    if (!(session->certificateProblems & certificateProblems[index].problem)) continue;
    session_finish(session, TLS_FAILED, certificateProblems[index].message);
    return;
  }
  char message[TLS_ERROR_CAPACITY];
  if (session->certificateProblems) snprintf(message, sizeof(message), "the server's certificate was rejected (0x%X)", (unsigned)session->certificateProblems);
  else if (result == MBEDTLS_ERR_SSL_CONN_EOF) snprintf(message, sizeof(message), "the server closed the connection during the TLS handshake");
  else if (result == MBEDTLS_ERR_SSL_FATAL_ALERT_MESSAGE) snprintf(message, sizeof(message), "the server refused the TLS handshake");
  else snprintf(message, sizeof(message), "the TLS handshake failed (-0x%04X)", (unsigned)-result);
  session_finish(session, TLS_FAILED, message);
}

static void session_setup(TlsSession* session) {
  session->isSetUp = true;
  session->startedMs = js_runtime_now();
  mbedtls_ssl_init(&session->ssl);
  if (setupError) {
    session_finish(session, TLS_FAILED, setupError);
    return;
  }
  if (mbedtls_ssl_setup(&session->ssl, &config) != 0 || mbedtls_ssl_set_hostname(&session->ssl, session->host) != 0) {
    session_finish(session, TLS_FAILED, "there is no memory left for a TLS connection");
    return;
  }
  mbedtls_ssl_set_verify(&session->ssl, verify_certificate, session);
  mbedtls_ssl_set_bio(&session->ssl, session, socket_send, socket_receive, NULL);
}

static bool session_handshake(TlsSession* session) {
  double startMs = js_runtime_now();
  int result = mbedtls_ssl_handshake(&session->ssl);
  session->handshakeBusyMs += js_runtime_now() - startMs;
  if (is_waiting(result)) return false;
  if (result != 0) {
    session_fail_handshake(session, result);
    return true;
  }
  char line[NET_HOST_CAPACITY + 96];
  snprintf(line, sizeof(line), "%s with %s in %.0f ms, %.0f ms of it computing", mbedtls_ssl_get_version(&session->ssl), session->host, js_runtime_now() - session->startedMs, session->handshakeBusyMs);
  net_log(line);
  session_finish(session, TLS_OPEN, "");
  return true;
}

static bool session_send(TlsSession* session) {
  if (session->sentLength == session->sending.length) {
    session->sending.length = 0;
    session->sentLength = 0;
    net_lock_enter(&tlsLock);
    ByteBuffer queued = session->toSend;
    session->toSend = session->sending;
    session->sending = queued;
    net_lock_leave(&tlsLock);
  }
  if (session->sending.length == 0) return false;
  int result = mbedtls_ssl_write(&session->ssl, session->sending.bytes + session->sentLength, session->sending.length - session->sentLength);
  if (is_waiting(result)) return false;
  if (result < 0) {
    session_finish(session, TLS_FAILED, "the connection was lost while sending");
    return true;
  }
  session->sentLength += (uint32_t)result;
  return true;
}

static bool session_receive(TlsSession* session) {
  net_lock_enter(&tlsLock);
  bool isFull = session->received.length >= RECEIVED_LIMIT;
  net_lock_leave(&tlsLock);
  if (isFull) return false;
  int result = mbedtls_ssl_read(&session->ssl, plainChunk, sizeof(plainChunk));
  if (is_waiting(result)) return false;
  if (result > 0) {
    net_lock_enter(&tlsLock);
    buffer_append(&session->received, plainChunk, (uint32_t)result);
    net_lock_leave(&tlsLock);
    return true;
  }
  if (result == 0 || result == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) session_finish(session, TLS_CLOSED, "");
  else if (result == MBEDTLS_ERR_SSL_CONN_EOF) session_finish(session, TLS_FAILED, "the server closed the connection");
  else session_finish(session, TLS_FAILED, "the secure connection broke");
  return true;
}

static void session_destroy(TlsSession* session, TlsState state) {
  if (state == TLS_OPEN) {
    for (uint32_t record = 0; record < CLOSE_FLUSH_RECORDS && session_send(session); record++) {}
    mbedtls_ssl_close_notify(&session->ssl);
  }
  if (session->isSetUp) mbedtls_ssl_free(&session->ssl);
  net_socket_close(session->socket);
  net_lock_enter(&tlsLock);
  TlsSession** link = &sessions;
  while (*link != session) link = &(*link)->next;
  *link = session->next;
  net_lock_leave(&tlsLock);
  buffer_free(&session->toSend);
  buffer_free(&session->received);
  buffer_free(&session->sending);
  free(session);
}

static bool session_step(TlsSession* session) {
  net_lock_enter(&tlsLock);
  bool isAbandoned = session->isAbandoned;
  TlsState state = session->state;
  net_lock_leave(&tlsLock);
  if (isAbandoned) {
    session_destroy(session, state);
    return true;
  }
  if (state == TLS_CLOSED || state == TLS_FAILED) return false;
  if (!session->isSetUp) {
    session_setup(session);
    return true;
  }
  if (state == TLS_HANDSHAKING) return session_handshake(session);
  bool hasSent = session_send(session);
  bool hasReceived = session->state == TLS_OPEN && session_receive(session);
  return hasSent || hasReceived;
}

void net_tls_thread(void* context) {
  setupError = setup();
  for (;;) {
    net_lock_enter(&tlsLock);
    TlsSession* session = sessions;
    net_lock_leave(&tlsLock);
    bool hasSessions = session != NULL;
    bool isBusy = false;
    while (session) {
      TlsSession* next = session->next;
      if (session_step(session)) isBusy = true;
      session = next;
    }
    if (!isBusy) usleep(hasSessions ? BUSY_SLEEP_MICROSECONDS : IDLE_SLEEP_MICROSECONDS);
  }
}

void tls_configure(const uint8_t* rootCertificates, uint32_t rootCertificatesLength, int64_t buildUnixTime) {
  rootBytes = rootCertificates;
  rootLength = rootCertificatesLength;
  buildTime = buildUnixTime;
  net_lock_init(&tlsLock);
}

TlsSession* tls_session_open(int32_t socket, const char* host) {
  if (!isThreadStarted) isThreadStarted = net_tls_thread_start();
  if (!isThreadStarted) return NULL;
  TlsSession* session = calloc(1, sizeof(TlsSession));
  session->socket = socket;
  strcpy(session->host, host);
  net_lock_enter(&tlsLock);
  session->next = sessions;
  sessions = session;
  net_lock_leave(&tlsLock);
  return session;
}

TlsState tls_session_exchange(TlsSession* session, ByteBuffer* outgoing, ByteBuffer* incoming, char* error) {
  net_lock_enter(&tlsLock);
  buffer_move(&session->toSend, outgoing);
  buffer_move(incoming, &session->received);
  TlsState state = session->state;
  if (error) memcpy(error, session->error, TLS_ERROR_CAPACITY);
  net_lock_leave(&tlsLock);
  return state;
}

void tls_session_close(TlsSession* session) {
  net_lock_enter(&tlsLock);
  session->isAbandoned = true;
  net_lock_leave(&tlsLock);
}
