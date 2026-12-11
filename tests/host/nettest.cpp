// SPDX-License-Identifier: GPL-3.0-or-later

// Calls the real Darwin socket dispatcher against local peers, without firmware.
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <unistd.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../../kernel/trap.h"
#include "../../kernel/darwin.h"
#include "../../kernel/gen/trap_names.inc"
#include "../../kernel/vm.h"

// Guest buffers use a stack in the guest address range. Copy-on-write and kqueue
// connection events are covered separately by the firmware tests.
namespace idroid::memobj { bool prepare_write(uint64_t, uint64_t) { return false; } }
namespace idroid::kevent { void socket_connecting(int) { } }
namespace idroid { char g_exe_path[1024] = "/usr/local/bin/nettest"; }
using namespace idroid::gen;
using idroid::trap::Sys;
uint64_t ptr(const void* p) { return reinterpret_cast<uint64_t>(p); }
Sys call(int n, std::initializer_list<uint64_t> args) {
  uint64_t a[8]{};
  size_t i = 0;
  for (auto v : args) a[i++] = v;
  Sys result;
  assert(idroid::trap::net_call(n, a, &result));
  return result;
}
uint64_t ok(int n, std::initializer_list<uint64_t> args) {
  Sys result = call(n, args);
  if (result.err) fprintf(stderr, "syscall %d: Darwin error %d\n", n, result.err);
  assert(!result.err);
  return result.v0;
}
struct Address {
  uint8_t length, family;
  uint16_t port;
  uint8_t rest[24];
};
Address loopback(bool ipv6) {
  Address a{};
  a.length = ipv6 ? 28 : 16;
  a.family = ipv6 ? 30 : 2;
  assert(inet_pton(ipv6 ? AF_INET6 : AF_INET, ipv6 ? "::1" : "127.0.0.1", a.rest + (ipv6 ? 4 : 0)) == 1);
  return a;
}
Address local(int fd) {
  Address a{};
  uint32_t length = sizeof a;
  ok(B_getsockname, {uint64_t(fd), ptr(&a), ptr(&length)});
  assert(length == a.length);
  return a;
}

void tcp(bool ipv6) {
  uint64_t server = ok(B_socket, {ipv6 ? 30u : 2u, SOCK_STREAM, 0});
  Address addr = loopback(ipv6);
  ok(B_bind, {server, ptr(&addr), addr.length});
  ok(B_listen, {server, 1});
  addr = local(server);
  assert(addr.port);
  uint8_t tiny[3] = {0, 0, 0xab};
  uint32_t len = 2;
  ok(B_getsockname, {server, ptr(tiny), ptr(&len)});
  assert(len == addr.length && tiny[0] == addr.length && tiny[1] == addr.family && tiny[2] == 0xab);
  uint64_t client = ok(B_socket, {ipv6 ? 30u : 2u, SOCK_STREAM, 0});
  if (ipv6) ok(B_connect_nocancel, {client, ptr(&addr), addr.length});
  else {
    struct Endpoints { uint32_t srcif, pad0; uint64_t src; uint32_t srclen, pad1; uint64_t dst; uint32_t dstlen, pad2; } ep{};
    ep.dst = ptr(&addr);
    ep.dstlen = addr.length;
    uint64_t sent = 99;
    uint32_t connection = 0;
    char initial[] = "start";
    iovec data{initial, 5};
    assert(call(B_connectx, {client, ptr(&ep), 0, 0, ptr(&data), 1, ptr(&sent), ptr(&connection)}).err
           == idroid::darwin::ENOTSUP_);  // upstream does not queue initial data
    ok(B_connectx, {client, ptr(&ep), 0, 0, 0, 0, ptr(&sent), ptr(&connection)});
    assert(sent == 0 && connection == 1);
  }
  Address peer{};
  len = sizeof peer;
  uint64_t accepted = ok(B_accept_nocancel, {server, ptr(&peer), ptr(&len)});
  assert(peer.family == addr.family && peer.port);
  char buf[16]{};
  int one = 1, actual = 0;
  ok(B_setsockopt, {client, IPPROTO_TCP, 1, ptr(&one), 4});
  len = 4;
  ok(B_getsockopt, {client, IPPROTO_TCP, 1, ptr(&actual), ptr(&len)});
  assert(actual == 1 && len == 4);
  struct { int64_t sec; int32_t us, pad; } timeout{0, 250000, 0}, readback{};
  ok(B_setsockopt, {client, 0xffff, 0x1006, ptr(&timeout), sizeof timeout});
  len = sizeof readback;
  ok(B_getsockopt, {client, 0xffff, 0x1006, ptr(&readback), ptr(&len)});
  assert(readback.sec == 0 && readback.us >= 250000 && readback.us < 300000 && readback.pad == 0);
  char greeting[] = "hello";
  assert(ok(B_sendto_nocancel, {client, ptr(greeting), 5, 0}) == 5);
  assert(ok(B_recvfrom_nocancel, {accepted, ptr(buf), 5, 0x2}) == 5 && !memcmp(buf, "hello", 5));
  assert(ok(B_recvfrom, {accepted, ptr(buf), 5, 0x40}) == 5 && !memcmp(buf, "hello", 5));
  assert(call(B_recvfrom, {accepted, ptr(buf), 5, 0x80}).err == idroid::darwin::EAGAIN_);
  assert(call(B_connect, {client, ptr(&addr), 1}).err == idroid::darwin::EINVAL_);
  assert(call(B_setsockopt, {client, 0xffff, 0x7777, ptr(&one), 4}).err == 42);
  ok(B_shutdown, {client, SHUT_WR});
  assert(ok(B_recvfrom, {accepted, ptr(buf), sizeof buf, 0}) == 0);
  close(accepted); close(client); close(server);
}

void udp(bool ipv6) {
  uint64_t server = ok(B_socket, {ipv6 ? 30u : 2u, SOCK_DGRAM, 0});
  uint64_t client = ok(B_socket, {ipv6 ? 30u : 2u, SOCK_DGRAM, 0});
  Address addr = loopback(ipv6);
  ok(B_bind, {server, ptr(&addr), addr.length});
  addr = local(server);
  char packet[] = "packet";
  assert(ok(B_sendto, {client, ptr(packet), 6, 0, ptr(&addr), addr.length}) == 6);
  char bytes[8]{};
  Address peer{};
  uint32_t len = sizeof peer;
  assert(ok(B_recvfrom, {server, ptr(bytes), sizeof bytes, 0, ptr(&peer), ptr(&len)}) == 6);
  assert(!memcmp(bytes, "packet", 6) && peer.family == addr.family && peer.port);
  struct Message { uint64_t name; uint32_t namelen, pad0; uint64_t iov; int32_t iovlen; uint32_t pad1; uint64_t control; uint32_t controllen; int32_t flags; } msg{};
  static_assert(sizeof msg == 48);
  char first[] = "ab", second[] = "cdef";
  iovec send_iov[2]{{first, 2}, {second, 4}};
  msg.name = ptr(&peer); msg.namelen = peer.length; msg.iov = ptr(send_iov); msg.iovlen = 2;
  assert(ok(B_sendmsg_nocancel, {server, ptr(&msg), 0}) == 6);
  iovec receive_iov[2]{{bytes, 1}, {bytes + 1, 3}};
  msg.name = ptr(&addr); msg.namelen = sizeof addr; msg.iov = ptr(receive_iov);
  assert(ok(B_recvmsg_nocancel, {client, ptr(&msg), 0}) == 4);
  assert(!memcmp(bytes, "abcd", 4) && (msg.flags & 0x10) && msg.namelen == addr.length);
  close(server); close(client);
}

void refused() {
  uint64_t server = ok(B_socket, {2, SOCK_STREAM, 0});
  Address addr = loopback(false);
  ok(B_bind, {server, ptr(&addr), addr.length});
  addr = local(server);
  // A bound, non-listening TCP socket reserves the port and deterministically refuses.
  uint64_t client = ok(B_socket, {2, SOCK_STREAM, 0});
  assert(fcntl(client, F_SETFL, O_NONBLOCK) == 0);
  Sys r = call(B_connect, {client, ptr(&addr), addr.length});
  assert(r.err == idroid::darwin::EINPROGRESS_);
  pollfd p{int(client), POLLOUT, 0};
  assert(poll(&p, 1, 1000) == 1);
  int error = 0;
  uint32_t len = 4;
  ok(B_getsockopt, {client, 0xffff, 0x1007, ptr(&error), ptr(&len)});
  assert(error == idroid::darwin::ECONNREFUSED_);
  close(client); close(server);
}
void* run_tests(void*) {
  tcp(false); tcp(true); udp(false); udp(true); refused();
  puts("done: IPv4/IPv6 TCP/UDP, connectx, message ABI, options and failed connect");
  return nullptr;
}
int main() {
  alarm(10);
  constexpr size_t size = 4 << 20;
  void* address = reinterpret_cast<void*>(0x1200000000ull);
  static_assert(0x1200000000ull >= idroid::vm::kGuestLo && 0x1200000000ull + size < idroid::vm::kGuestHi);
  void* stack = mmap(address, size, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  assert(stack == address);
  pthread_attr_t attr;
  assert(pthread_attr_init(&attr) == 0);
  assert(pthread_attr_setstack(&attr, stack, size) == 0);
  pthread_t thread;
  assert(pthread_create(&thread, &attr, run_tests, nullptr) == 0);
  assert(pthread_join(thread, nullptr) == 0);
  pthread_attr_destroy(&attr);
  munmap(stack, size);
}
