#include <stdlib.h>
#include <string.h>
#include "net-socket.h"
#include "net-xam.h"

#define AF_INET 2
#define SOL_SOCKET 0xFFFF
#define TCP_NODELAY 1
#define SO_MARK_INSECURE 0x5801
#define FIONBIO 0x8004667Eu
#define WSAEWOULDBLOCK 10035
#define WSAEINPROGRESS 10036
#define HOST_EAGAIN 11
#define HOST_EINPROGRESS 115
#define HOST_SELECT_DESCRIPTOR_LIMIT 1024
#define WINSOCK_VERSION 0x0202
#define WSADATA_SIZE 400
#define STARTUP_PARAMS_SIZE 13
#define NOTIFICATION_EVENT 0
#define USER_MODE 1
#define STATUS_TIMEOUT 0x102

struct NetLookup {
  HANDLE event;
  XNDNS* result;
  EmulatorLookup* emulatorLookup;
};

static bool isStarted;
static bool hasFailed;
static bool isEmulator;

static bool would_block(void) {
  int32_t error = NetDll_WSAGetLastError();
  return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS || error == HOST_EAGAIN || error == HOST_EINPROGRESS;
}

bool net_socket_startup(void) {
  if (isStarted || hasFailed) return isStarted;
  const uint8_t params[STARTUP_PARAMS_SIZE] = {STARTUP_PARAMS_SIZE, 0, 8, 32, 63, 32};
  static uint8_t wsaData[WSADATA_SIZE];
  if (NetDll_XNetStartup(XNCALLER_TITLE, params) != 0 || NetDll_WSAStartup(XNCALLER_TITLE, WINSOCK_VERSION, wsaData) != 0) {
    DbgPrint("RNX: net: XNetStartup failed\n");
    hasFailed = true;
    return false;
  }
  isStarted = true;
  isEmulator = XamGetSystemVersion() == 0;
  return true;
}

static int32_t socket_fail(int32_t socket, const char* step) {
  DbgPrint("RNX: net: %s failed with WSA error %d\n", step, NetDll_WSAGetLastError());
  if (socket != NET_SOCKET_INVALID) NetDll_closesocket(XNCALLER_TITLE, socket);
  return NET_SOCKET_INVALID;
}

int32_t net_socket_open(int32_t type, int32_t protocol, uint32_t address, uint16_t port) {
  if (!net_socket_startup()) return NET_SOCKET_INVALID;
  int32_t socket = NetDll_socket(XNCALLER_TITLE, AF_INET, type, protocol);
  if (socket == NET_SOCKET_INVALID) return socket_fail(socket, "socket");
  uint32_t on = 1;
  uint32_t isNonBlocking = 1;
  if (NetDll_setsockopt(XNCALLER_TITLE, socket, SOL_SOCKET, SO_MARK_INSECURE, &on, sizeof(on)) != 0) return socket_fail(socket, "marking the socket insecure");
  if (NetDll_ioctlsocket(XNCALLER_TITLE, socket, FIONBIO, &isNonBlocking) != 0) return socket_fail(socket, "making the socket non-blocking");
  if (protocol == IPPROTO_TCP) NetDll_setsockopt(XNCALLER_TITLE, socket, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
  XSOCKADDR_IN target = {AF_INET, port, address, {0}};
  if (NetDll_connect(XNCALLER_TITLE, socket, &target, sizeof(target)) != 0 && !would_block()) return socket_fail(socket, "connect");
  return socket;
}

int32_t net_socket_connect(uint32_t address, uint16_t port) {
  return net_socket_open(SOCK_STREAM, IPPROTO_TCP, address, port);
}

NetProgress net_socket_connected(int32_t socket) {
  WSA_FD_SET writable = {1, {socket}};
  WSA_FD_SET failed = {1, {socket}};
  const WSA_TIMEVAL now = {0, 0};
  if (NetDll_select(XNCALLER_TITLE, HOST_SELECT_DESCRIPTOR_LIMIT, NULL, &writable, &failed, &now) < 0) return NET_FAILED;
  if (failed.count) return NET_FAILED;
  return writable.count ? NET_READY : NET_PENDING;
}

int32_t net_socket_send(int32_t socket, const uint8_t* bytes, uint32_t length) {
  int32_t sent = NetDll_send(XNCALLER_TITLE, socket, bytes, (int32_t)length, 0);
  if (sent >= 0) return sent;
  return isEmulator || would_block() ? 0 : NET_SOCKET_INVALID;
}

int32_t net_socket_receive(int32_t socket, uint8_t* bytes, uint32_t capacity) {
  int32_t received = isEmulator ? NetDll_recvfrom(XNCALLER_TITLE, socket, bytes, (int32_t)capacity, 0, NULL, NULL) : NetDll_recv(XNCALLER_TITLE, socket, bytes, (int32_t)capacity, 0);
  if (received >= 0) return received;
  return would_block() ? NET_SOCKET_WOULD_BLOCK : NET_SOCKET_INVALID;
}

void net_socket_close(int32_t socket) {
  NetDll_closesocket(XNCALLER_TITLE, socket);
}

NetLookup* net_lookup_start(const char* host) {
  if (!net_socket_startup()) return NULL;
  NetLookup* lookup = calloc(1, sizeof(NetLookup));
  if (isEmulator) {
    lookup->emulatorLookup = emulator_lookup_start(host);
    return lookup;
  }
  if (NtCreateEvent(&lookup->event, NULL, NOTIFICATION_EVENT, 0) < 0) {
    free(lookup);
    return NULL;
  }
  if (NetDll_XNetDnsLookup(XNCALLER_TITLE, host, lookup->event, &lookup->result) != 0 || !lookup->result) {
    net_lookup_free(lookup);
    return NULL;
  }
  return lookup;
}

NetProgress net_lookup_poll(NetLookup* lookup, uint32_t* address) {
  if (lookup->emulatorLookup) return emulator_lookup_poll(lookup->emulatorLookup, address);
  LARGE_INTEGER now = {0};
  if (NtWaitForSingleObjectEx(lookup->event, USER_MODE, 0, &now) == STATUS_TIMEOUT) return NET_PENDING;
  if (lookup->result->status != 0 || lookup->result->count == 0) return NET_FAILED;
  *address = lookup->result->addresses[0];
  return NET_READY;
}

void net_lookup_free(NetLookup* lookup) {
  if (lookup->emulatorLookup) emulator_lookup_free(lookup->emulatorLookup);
  if (lookup->result) NetDll_XNetDnsRelease(XNCALLER_TITLE, lookup->result);
  if (lookup->event) NtClose(lookup->event);
  free(lookup);
}
