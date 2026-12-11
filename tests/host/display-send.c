// SPDX-License-Identifier: GPL-3.0-or-later

// A stalled GPU host must not block the Android UI while it holds the display mutex.
#include <assert.h>
#include <time.h>
#include <unistd.h>
#include "../../kernel/display_send.h"

int main(void) {
  alarm(3);
  int pair[2];
  assert(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, pair) == 0);
  int size = 1024;
  assert(setsockopt(pair[0], SOL_SOCKET, SO_SNDBUF, &size, sizeof size) == 0);
  struct DisplayPacket packet = {kDisplayReleased, 1, 0, 0, 0};
  assert(display_reply(pair[0], &packet));
  struct DisplayPacket received;
  assert(recv(pair[1], &received, sizeof received, 0) == sizeof received);
  assert(received.magic == kDisplayReleased && received.a == 1);
  struct timespec start, end;
  clock_gettime(CLOCK_MONOTONIC, &start);
  int sent = 0;
  while (display_reply(pair[0], &packet)) assert(++sent < 10000);
  clock_gettime(CLOCK_MONOTONIC, &end);
  assert((end.tv_sec - start.tv_sec) * 1000000000LL + end.tv_nsec - start.tv_nsec < 100000000LL);
  // Saturation shuts the session down, so a receive thread can reconnect.
  assert(recv(pair[0], &received, sizeof received, 0) == 0);
  close(pair[0]); close(pair[1]);
  return 0;
}
