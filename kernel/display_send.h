// SPDX-License-Identifier: GPL-3.0-or-later

// Display replies may be sent while the layer's mutex is held, including on the UI
// thread. Backpressure must end the session, never wait for its receive thread (which
// needs the same mutex). Reconnecting releases all of the host's outstanding images.
#pragma once
#include <errno.h>
#include <sys/socket.h>
#include "display_link.h"

static inline int display_reply(int fd, const struct DisplayPacket* packet) {
  ssize_t n;
  do n = send(fd, packet, sizeof *packet, MSG_NOSIGNAL | MSG_DONTWAIT);
  while (n < 0 && errno == EINTR);
  if (n == (ssize_t)sizeof *packet) return 1;
  shutdown(fd, SHUT_RDWR);
  return 0;
}
