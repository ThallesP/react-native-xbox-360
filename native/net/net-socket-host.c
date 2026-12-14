#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>
#include "net-socket.h"

struct NetLookup {
  bool isFound;
  uint32_t address;
};

bool net_socket_startup(void) {
  return true;
}

int32_t net_socket_connect(uint32_t address, uint16_t port) {
  int descriptor = socket(AF_INET, SOCK_STREAM, 0);
  if (descriptor < 0) return NET_SOCKET_INVALID;
  int on = 1;
  setsockopt(descriptor, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
  fcntl(descriptor, F_SETFL, O_NONBLOCK);
  struct sockaddr_in target = {.sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = htonl(address)};
  if (connect(descriptor, (struct sockaddr*)&target, sizeof(target)) != 0 && errno != EINPROGRESS) {
    close(descriptor);
    return NET_SOCKET_INVALID;
  }
  return descriptor;
}

NetProgress net_socket_connected(int32_t socket) {
  struct pollfd entry = {.fd = socket, .events = POLLOUT};
  if (poll(&entry, 1, 0) <= 0) return NET_PENDING;
  int error = 0;
  socklen_t length = sizeof(error);
  getsockopt(socket, SOL_SOCKET, SO_ERROR, &error, &length);
  return error ? NET_FAILED : NET_READY;
}

int32_t net_socket_send(int32_t socket, const uint8_t* bytes, uint32_t length) {
  ssize_t sent = send(socket, bytes, length, MSG_NOSIGNAL);
  if (sent >= 0) return (int32_t)sent;
  return errno == EAGAIN || errno == EWOULDBLOCK ? 0 : NET_SOCKET_INVALID;
}

int32_t net_socket_receive(int32_t socket, uint8_t* bytes, uint32_t capacity) {
  ssize_t received = recv(socket, bytes, capacity, 0);
  if (received >= 0) return (int32_t)received;
  return errno == EAGAIN || errno == EWOULDBLOCK ? NET_SOCKET_WOULD_BLOCK : NET_SOCKET_INVALID;
}

void net_socket_close(int32_t socket) {
  close(socket);
}

NetLookup* net_lookup_start(const char* host) {
  NetLookup* lookup = calloc(1, sizeof(NetLookup));
  struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM};
  struct addrinfo* found = NULL;
  if (getaddrinfo(host, NULL, &hints, &found) == 0 && found) {
    lookup->isFound = true;
    lookup->address = ntohl(((struct sockaddr_in*)found->ai_addr)->sin_addr.s_addr);
    freeaddrinfo(found);
  }
  return lookup;
}

NetProgress net_lookup_poll(NetLookup* lookup, uint32_t* address) {
  if (!lookup->isFound) return NET_FAILED;
  *address = lookup->address;
  return NET_READY;
}

void net_lookup_free(NetLookup* lookup) {
  free(lookup);
}
