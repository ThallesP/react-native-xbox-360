#pragma once

#include <stdbool.h>
#include <stdint.h>

#define NET_SOCKET_INVALID (-1)
#define NET_SOCKET_WOULD_BLOCK (-2)

typedef enum {
  NET_PENDING,
  NET_READY,
  NET_FAILED,
} NetProgress;

typedef struct NetLookup NetLookup;

bool net_socket_startup(void);
int32_t net_socket_connect(uint32_t address, uint16_t port);
NetProgress net_socket_connected(int32_t socket);
int32_t net_socket_send(int32_t socket, const uint8_t* bytes, uint32_t length);
int32_t net_socket_receive(int32_t socket, uint8_t* bytes, uint32_t capacity);
void net_socket_close(int32_t socket);

NetLookup* net_lookup_start(const char* host);
NetProgress net_lookup_poll(NetLookup* lookup, uint32_t* address);
void net_lookup_free(NetLookup* lookup);
