// SPDX-License-Identifier: GPL-3.0-or-later

// Safari's MachSendRight::adopt checks this MIG routine before it uses shared memory.
// Exercise the actual IPC table and wire reply, with no firmware or running guest.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include "../../kernel/ipc.h"
#include "../../kernel/mig.h"
#include "../../kernel/proc.h"
#include "../../kernel/shm.h"
#include "../../kernel/gen/mig_names.inc"

namespace idroid { char g_exe_path[1024] = "portrefs-test"; }

static int get_refs(uint32_t name, uint32_t right, uint32_t* refs) {
  uint32_t args[] = {name, right};
  idroid::mig::Request request{};
  request.id = idroid::gen::MIG_mach_port_get_refs;
  request.kobj_data = idroid::ipc::current_task();
  request.data = reinterpret_cast<uint8_t*>(args);
  uint8_t reply[64]{};
  uint32_t length = 0;
  uint64_t notifier = 0;
  idroid::trap::Ctx ctx{};
  assert(idroid::mig::serve(ctx, idroid::mig::Kobj::kTask, request, reply, sizeof reply, &length, &notifier) == 0);
  assert(notifier == 0);
  assert(length >= 36);
  int32_t result;
  memcpy(&result, reply + 32, 4);
  if (!result) {
    assert(length == 40);
    memcpy(refs, reply + 36, 4);
  }
  return result;
}

static void expect(uint32_t name, uint32_t right, uint32_t wanted) {
  uint32_t refs = 999;
  int result = get_refs(name, right, &refs);
  if (result || refs != wanted)
    fprintf(stderr, "get_refs(%#x, %u): kr %d, refs %u (wanted %u)\n", name, right, result, refs, wanted);
  assert(result == 0 && refs == wanted);
}

int main() {
  alarm(10);
  using namespace idroid;
  shm::init();
  ipc::init(100);
  proc::init_first(100);
  uint32_t port = ipc::port_allocate(1);
  expect(port, 1, 1);
  expect(port, 0, 0);
  expect(port, 4, 0);
  assert(ipc::port_insert_right(port, port, 20 /* MAKE_SEND */) == 0);
  expect(port, 0, 1);
  assert(ipc::port_mod_refs(port, 0, 2) == 0);
  expect(port, 0, 3);
  expect(port, 1, 1);
  assert(ipc::port_mod_refs(port, 1, -1) == 0);
  expect(port, 0, 0);
  expect(port, 1, 0);
  expect(port, 4, 3);
  assert(ipc::port_mod_refs(port, 4, -3) == 0);
  uint32_t refs = 0;
  assert(get_refs(port, 0, &refs) == 15 /* KERN_INVALID_NAME */);
  // XNU permits null/dead send and send-once names in this query.
  expect(0, 0, 1);
  expect(UINT32_MAX, 2, 1);
  assert(get_refs(0, 1, &refs) == 15);
  uint32_t set = ipc::port_allocate(3);
  expect(set, 3, 1);
  expect(set, 0, 0);
  assert(get_refs(set, 5, &refs) == 18 /* KERN_INVALID_VALUE */);
  uint32_t dead = ipc::port_allocate(4);
  expect(dead, 4, 1);
  expect(dead, 0, 0);
  puts("done: mach_port_get_refs MIG replies and live/dead reference counts");
}
