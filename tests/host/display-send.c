// SPDX-License-Identifier: GPL-3.0-or-later

#define _GNU_SOURCE

// Exercise the relay itself: a full output queue must not block the opposite direction.
#include <assert.h>
#define main display_relay_main
#include "../../tools/display-relay.c"
#undef main

int main(void) {
  alarm(3);
  int source[2], destination[2];
  assert(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, source) == 0);
  assert(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, destination) == 0);
  const struct DisplayPacket packet = {kDisplayShowing, 1, 0, 0, 0};
  struct DisplayPacket received;
  assert(send(source[0], &packet, sizeof packet, 0) == sizeof packet);
  assert(carry(source[1], destination[0]) == 1);
  assert(recv(destination[1], &received, sizeof received, 0) == sizeof received);
  assert(memcmp(&packet, &received, sizeof packet) == 0);

  while (send(destination[0], &packet, sizeof packet, MSG_DONTWAIT) == sizeof packet) {}
  assert(errno == EAGAIN || errno == EWOULDBLOCK);
  assert(send(source[0], &packet, sizeof packet, 0) == sizeof packet);
  assert(carry(source[1], destination[0]) == 0);
  close(source[0]);
  close(source[1]);
  close(destination[0]);
  close(destination[1]);
  puts("done: relay forwards packets and exits on output backpressure");
  return 0;
}
