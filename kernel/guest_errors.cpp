// SPDX-License-Identifier: GPL-3.0-or-later

#include "guest_errors.h"

#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <atomic>
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstring>

#include "log.h"
#include "aks.h"
#include "vm.h"

namespace idroid {
extern char g_exe_path[1024];
namespace {
char g_names[256];
bool g_active;
std::atomic<bool> g_observed{false};
std::atomic<uint64_t> g_security_seen[2][2]{};
constexpr size_t kCaptureLimit = 4096;
struct Buffer { char bytes[512]{}; size_t size = 0; };
thread_local Buffer g_buffers[2];

// NSError description interfaces used by Foundation, AuthKit, Accounts and CFNetwork.
// Only these constant names and signed 32-bit codes may reach the diagnostic log.
constexpr const char* kDomains[] = {
    "NSCocoaErrorDomain", "NSURLErrorDomain", "NSPOSIXErrorDomain", "NSOSStatusErrorDomain",
    "kCFErrorDomainCFNetwork", "AKAuthenticationError", "AKAuthenticationErrorDomain",
    "AKErrorDomain", "AKAnisetteError", "AKAnisetteErrorDomain", "AAErrorDomain",
    "AMSErrorDomain", "ASDErrorDomain", "ACErrorDomain", "com.apple.accounts"};

bool boundary(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ',' || c == ')' || c == ']' || c == '}';
}

const char* program() {
  const char* base = strrchr(g_exe_path, '/');
  return base ? base + 1 : g_exe_path;
}

uint64_t monotonic_ms() {
  timespec now{};
  if (clock_gettime(CLOCK_MONOTONIC, &now)) return 0;
  return static_cast<uint64_t>(now.tv_sec) * 1000 + static_cast<uint64_t>(now.tv_nsec) / 1000000;
}

void scan(Buffer& buffer) {
  for (const char* at = buffer.bytes; (at = strstr(at, "Error Domain=")); ++at) {
    const char* name = at + strlen("Error Domain=");
    for (const char* domain : kDomains) {
      size_t length = strlen(domain);
      if (strncmp(name, domain, length) || !boundary(name[length])) continue;
      const char* code = name + length;
      while (*code == ' ' || *code == '\t') ++code;
      if (strncmp(code, "Code=", 5)) continue;
      code += 5;
      bool negative = *code == '-';
      if (*code == '-' || *code == '+') ++code;
      if (*code < '0' || *code > '9') continue;
      uint64_t number = 0, limit = uint64_t{INT32_MAX} + (negative ? 1 : 0);
      bool overflow = false;
      while (*code >= '0' && *code <= '9') {
        number = number * 10 + static_cast<unsigned>(*code++ - '0');
        if (number > limit) { overflow = true; break; }
      }
      // Wait for a delimiter: a code split between writes must never become a partial code.
      if (overflow || !boundary(*code)) continue;
      int64_t value = negative ? -static_cast<int64_t>(number) : static_cast<int64_t>(number);
      logf("ikernel: guest-error program=%s host-pid=%d domain=%s code=%d mono-ms=%llu", program(), getpid(),
           domain, static_cast<int32_t>(value), static_cast<unsigned long long>(monotonic_ms()));
      size_t used = static_cast<size_t>(code + 1 - buffer.bytes);
      memmove(buffer.bytes, buffer.bytes + used, buffer.size - used);
      buffer.size -= used;
      buffer.bytes[buffer.size] = 0;
      scan(buffer);
      return;
    }
  }
}

void feed(int fd, const char* bytes, size_t size) {
  if (!g_observed.exchange(true))
    logf("ikernel: guest-error program=%s host-pid=%d stdio-observed", program(), getpid());
  Buffer& buffer = g_buffers[fd - 1];
  for (size_t i = 0; i < size; ++i) {
    char c = bytes[i];
    if (!c) { buffer = {}; continue; }
    if (buffer.size == sizeof buffer.bytes - 1) {
      constexpr size_t keep = sizeof buffer.bytes / 2;
      memmove(buffer.bytes, buffer.bytes + buffer.size - keep, keep);
      buffer.size = keep;
    }
    buffer.bytes[buffer.size++] = c;
    buffer.bytes[buffer.size] = 0;
    if (boundary(c)) scan(buffer);
    if (c == '\n' || c == '\r') buffer = {};
  }
}

// The kernel copies untrusted bytes through a private pipe so unmapped guest pages yield
// EFAULT rather than a host fault. Chunks stay below PIPE_BUF and are drained immediately.
// The pipe is memory-only; none of the unfiltered bytes is written to a log or a file.
bool copy_guest(void* out, const void* in, size_t size) {
  if (!size) return true;
  int fds[2];
  if (pipe2(fds, O_CLOEXEC)) return false;
  size_t at = 0;
  bool ok = true;
  while (at < size) {
    size_t count = size - at > 256 ? 256 : size - at;
    ssize_t sent;
    do sent = write(fds[1], static_cast<const char*>(in) + at, count);
    while (sent < 0 && errno == EINTR);
    if (sent <= 0) { if (!sent) errno = EFAULT; ok = false; break; }
    size_t received = 0;
    while (received < static_cast<size_t>(sent)) {
      ssize_t n = read(fds[0], static_cast<char*>(out) + at + received, sent - received);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) { if (!n) errno = EFAULT; ok = false; break; }
      received += static_cast<size_t>(n);
    }
    if (!ok) break;
    at += received;
  }
  int saved = errno;
  close(fds[0]); close(fds[1]);
  errno = saved;
  return ok;
}

bool capture(int fd, const void* source, size_t size) {
  char bytes[512];
  size_t at = 0;
  while (at < size) {
    size_t count = size - at > sizeof bytes ? sizeof bytes : size - at;
    if (!copy_guest(bytes, static_cast<const char*>(source) + at, count)) return false;
    feed(fd, bytes, count);
    at += count;
  }
  return true;
}

bool valid(const void* bytes, size_t size) {
  return !size || vm::range_in_guest(reinterpret_cast<uint64_t>(bytes), size);
}
}  // namespace

bool guest_errors_configure(const char* names) {
  size_t length = strlen(names);
  if (!length || length >= sizeof g_names) return false;
  bool token = false;
  for (size_t i = 0; i < length; ++i) {
    char c = names[i];
    if (c == ',') { if (!token) return false; token = false; }
    else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
             c == '.' || c == '_' || c == '-') token = true;
    else return false;
  }
  if (!token) return false;
  memcpy(g_names, names, length + 1);
  return true;
}

bool guest_errors_configured() { return g_names[0]; }
bool guest_errors_for(const char* path) {
  const char* base = strrchr(path, '/'); base = base ? base + 1 : path;
  size_t length = strlen(base);
  for (const char* at = g_names; *at;) {
    const char* end = strchr(at, ',');
    size_t count = end ? static_cast<size_t>(end - at) : strlen(at);
    if (count == length && !strncmp(at, base, length)) return true;
    at += count + (end ? 1 : 0);
  }
  return false;
}

void guest_errors_reset() {
  g_buffers[0] = {}; g_buffers[1] = {}; g_observed = false;
  for (auto& service : g_security_seen)
    for (auto& word : service) word.store(0, std::memory_order_relaxed);
}
void guest_errors_program(const char* path) { g_active = guest_errors_for(path); guest_errors_reset(); }
bool guest_errors_active() { return g_active; }
bool guest_errors_handles(int fd) { return g_active && (fd == 1 || fd == 2); }

void guest_errors_keychain_error(uint32_t selector, int32_t result, const void* request,
                                size_t size, int64_t key_class) {
  if (!g_active || !result) return;
  auto bounded = [](int64_t value) { return value >= 0 && value <= 31 ? static_cast<int>(value) : -1; };
  const char* operation = selector == 11 ? "unwrap" : selector == 10 ? "wrap" : "other";
  int type = -1, cls = bounded(key_class);
  if (selector == 43 && request && size) {
    aks::DerView req{static_cast<const uint8_t*>(request), size}, op, value;
    if (aks::dict_find(req, "o", op) && aks::read_exact_tlv(op, aks::kTagUtf8, value)) {
      for (const char* known : {"oc", "oe", "ow", "od", "ouw", "ocwe", "ocww", "odel"})
        if (aks::str_eq(value, known)) { operation = known; break; }
    }
    int64_t number;
    if (aks::dict_find(req, "kt", value) && aks::read_int(value, number)) type = bounded(number);
    if (aks::dict_find(req, "bc", value) && aks::read_int(value, number)) cls = bounded(number);
    if (aks::dict_find(req, "rk", value)) {
      aks::ParsedRefKey key;
      int32_t status = aks::parse_ref_key_blob(value, key);
      if (!status || status == aks::kReturnUnsupported) {
        type = bounded(key.key_type);
        cls = bounded(key.key_class);
      }
    }
  }
  logf("ikernel: guest-key-error program=%s host-pid=%d selector=%u op=%s key-type=%d key-class=%d result=%#x mono-ms=%llu",
       program(), getpid(), selector, operation, type, cls, static_cast<uint32_t>(result),
       static_cast<unsigned long long>(monotonic_ms()));
}

void guest_errors_security_placeholder(GuestSecurityService service, uint32_t selector) {
  if (!g_active) return;
  const char* name;
  unsigned index;
  switch (service) {
    case GuestSecurityService::KeyStore: name = "AppleKeyStore"; index = 0; break;
    case GuestSecurityService::SepManager: name = "AppleSEPManager"; index = 1; break;
    default: return;
  }
  // The known selector range and one marker for all others: never echo arbitrary integers
  // repeatedly, and never take any request/response bytes into this diagnostic interface.
  const unsigned word = selector < 64 ? 0 : 1;
  const uint64_t bit = uint64_t{1} << (selector < 64 ? selector : 0);
  if (g_security_seen[index][word].fetch_or(bit, std::memory_order_relaxed) & bit) return;
  logf("ikernel: guest-security-placeholder program=%s host-pid=%d service=%s selector=%d result=0 mode=zero-output mono-ms=%llu",
       program(), getpid(), name, selector < 64 ? static_cast<int>(selector) : -1,
       static_cast<unsigned long long>(monotonic_ms()));
}

ssize_t guest_errors_write(int fd, const void* bytes, size_t size) {
  if (!guest_errors_handles(fd)) { errno = EBADF; return -1; }
  if (size > static_cast<size_t>(SSIZE_MAX)) { errno = EINVAL; return -1; }
  if (!valid(bytes, size)) { errno = EFAULT; return -1; }
  size_t count = size > kCaptureLimit ? kCaptureLimit : size;
  if (!capture(fd, bytes, count)) return -1;
  if (count != size) g_buffers[fd - 1] = {};
  return static_cast<ssize_t>(size);
}

ssize_t guest_errors_writev(int fd, const iovec* vectors, int count) {
  if (!guest_errors_handles(fd)) { errno = EBADF; return -1; }
  if (count < 0 || count > 1024) { errno = EINVAL; return -1; }
  if (!valid(vectors, count * sizeof(iovec))) { errno = EFAULT; return -1; }
  // Keep the host trap stack small. Validate headers in bounded batches, then
  // re-read and revalidate only the batches whose payloads fit the capture budget.
  iovec local[16];
  size_t total = 0;
  for (int at = 0; at < count; at += 16) {
    int batch = count - at > 16 ? 16 : count - at;
    if (!copy_guest(local, vectors + at, batch * sizeof(iovec))) return -1;
    for (int i = 0; i < batch; ++i) {
      if (!valid(local[i].iov_base, local[i].iov_len)) { errno = EFAULT; return -1; }
      if (local[i].iov_len > static_cast<size_t>(SSIZE_MAX) - total) { errno = EINVAL; return -1; }
      total += local[i].iov_len;
    }
  }
  size_t budget = total > kCaptureLimit ? kCaptureLimit : total;
  for (int at = 0; at < count && budget; at += 16) {
    int batch = count - at > 16 ? 16 : count - at;
    if (!copy_guest(local, vectors + at, batch * sizeof(iovec))) return -1;
    for (int i = 0; i < batch && budget; ++i) {
      if (!valid(local[i].iov_base, local[i].iov_len)) { errno = EFAULT; return -1; }
      size_t take = local[i].iov_len > budget ? budget : local[i].iov_len;
      if (!capture(fd, local[i].iov_base, take)) return -1;
      budget -= take;
    }
  }
  if (total > kCaptureLimit) g_buffers[fd - 1] = {};
  return static_cast<ssize_t>(total);
}
}  // namespace idroid
