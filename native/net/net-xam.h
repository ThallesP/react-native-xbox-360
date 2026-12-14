#pragma once

#include <stdint.h>
#include "net-socket.h"
#include "xbox.h"

#define XNCALLER_TITLE 1
#define SOCK_STREAM 1
#define SOCK_DGRAM 2
#define IPPROTO_TCP 6
#define IPPROTO_UDP 17
#define XNET_DNS_ADDRESS_COUNT 8
#define WSA_FD_SET_SOCKET_COUNT 64

typedef struct {
  int32_t status;
  uint32_t count;
  uint32_t addresses[XNET_DNS_ADDRESS_COUNT];
} XNDNS;

typedef struct {
  uint32_t count;
  int32_t sockets[WSA_FD_SET_SOCKET_COUNT];
} WSA_FD_SET;

typedef struct {
  int32_t seconds;
  int32_t microseconds;
} WSA_TIMEVAL;

typedef struct {
  uint16_t family;
  uint16_t port;
  uint32_t address;
  uint8_t zero[8];
} XSOCKADDR_IN;

int32_t NetDll_XNetStartup(uint32_t caller, const uint8_t* params);
int32_t NetDll_WSAStartup(uint32_t caller, uint16_t version, void* data);
int32_t NetDll_WSAGetLastError(void);
int32_t NetDll_socket(uint32_t caller, int32_t family, int32_t type, int32_t protocol);
int32_t NetDll_closesocket(uint32_t caller, int32_t socket);
int32_t NetDll_setsockopt(uint32_t caller, int32_t socket, int32_t level, int32_t name, const void* value, int32_t length);
int32_t NetDll_ioctlsocket(uint32_t caller, int32_t socket, uint32_t command, uint32_t* argument);
int32_t NetDll_connect(uint32_t caller, int32_t socket, const void* address, int32_t length);
int32_t NetDll_select(uint32_t caller, int32_t count, WSA_FD_SET* read, WSA_FD_SET* write, WSA_FD_SET* error, const WSA_TIMEVAL* timeout);
int32_t NetDll_send(uint32_t caller, int32_t socket, const void* buffer, int32_t length, int32_t flags);
int32_t NetDll_recv(uint32_t caller, int32_t socket, void* buffer, int32_t length, int32_t flags);
int32_t NetDll_XNetDnsLookup(uint32_t caller, const char* name, HANDLE event, XNDNS** result);
int32_t NetDll_XNetDnsRelease(uint32_t caller, XNDNS* result);
int32_t NetDll_XNetRandom(uint32_t caller, uint8_t* bytes, uint32_t length);
int32_t NetDll_recvfrom(uint32_t caller, int32_t socket, void* buffer, int32_t length, int32_t flags, void* address, int32_t* addressLength);
void XeCryptRandom(uint8_t* bytes, uint32_t length);

typedef struct EmulatorLookup EmulatorLookup;

int32_t net_socket_open(int32_t type, int32_t protocol, uint32_t address, uint16_t port);
EmulatorLookup* emulator_lookup_start(const char* host);
NetProgress emulator_lookup_poll(EmulatorLookup* lookup, uint32_t* address);
void emulator_lookup_free(EmulatorLookup* lookup);
