// SPDX-License-Identifier: GPL-3.0-or-later

// Exercise privacy, fragmented stdio, vector ABI, and inaccessible guest memory.
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include "../../kernel/guest_errors.h"
#include "../../kernel/log.h"

namespace idroid { char g_exe_path[1024] = "/Applications/Preferences.app/Preferences"; }

static std::string output() {
  struct stat st{};
  assert(fstat(idroid::kLogFd, &st) == 0);
  std::string text(static_cast<size_t>(st.st_size), '\0');
  if (!text.empty()) assert(pread(idroid::kLogFd, text.data(), text.size(), 0) == static_cast<ssize_t>(text.size()));
  return text;
}
static void clear() {
  assert(ftruncate(idroid::kLogFd, 0) == 0);
  assert(lseek(idroid::kLogFd, 0, SEEK_SET) == 0);
  idroid::guest_errors_reset();
}

int main() {
  alarm(10);
  using namespace idroid;
  assert(!guest_errors_configured() && !guest_errors_handles(2));
  for (const char* invalid : {"", ",", "akd,", "akd,,adid", "/akd", "akd adid"})
    assert(!guest_errors_configure(invalid));
  assert(guest_errors_configure("Preferences,akd"));
  assert(guest_errors_for("/Applications/Preferences.app/Preferences"));
  assert(!guest_errors_for("/usr/libexec/appleaccountd"));
  guest_errors_program("/sbin/launchd");
  assert(!guest_errors_active());
  guest_errors_program(g_exe_path);
  assert(guest_errors_handles(1) && guest_errors_handles(2) && !guest_errors_handles(3));

  int sink = memfd_create("guest-errors-test", MFD_CLOEXEC);
  assert(sink >= 0 && dup2(sink, kLogFd) == kLogFd);
  close(sink);
  size_t page = static_cast<size_t>(sysconf(_SC_PAGESIZE)), size = page * 32;
  char* memory = static_cast<char*>(mmap(reinterpret_cast<void*>(0x1200000000ull), size,
      PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0));
  assert(memory == reinterpret_cast<void*>(0x1200000000ull));
  auto send = [&](const std::string& text, int fd = 2) {
    assert(text.size() < page * 8);
    memcpy(memory, text.data(), text.size());
    assert(guest_errors_write(fd, memory, text.size()) == static_cast<ssize_t>(text.size()));
  };

  clear();
  send("email=person@example.invalid password=fixture-only token=fixture-token\n");
  assert(output().find("stdio-observed") != std::string::npos);
  assert(output().find("person@example.invalid") == std::string::npos);
  assert(output().find("fixture") == std::string::npos);
  assert(output().find("domain=") == std::string::npos);

  clear();
  send("Error Domain=AKAuthenticationError Code=-7005 UserInfo={password=fixture-only}\n");
  assert(output().find("domain=AKAuthenticationError code=-7005") != std::string::npos);
  assert(output().find("UserInfo") == std::string::npos && output().find("fixture") == std::string::npos);

  clear();
  send("Error Domain=NSCocoaErrorDomain Code=40");
  assert(output().find("domain=") == std::string::npos);
  send("99 ");
  assert(output().find("domain=NSCocoaErrorDomain code=4099") != std::string::npos);
  assert(output().find("code=40\n") == std::string::npos);

  clear();
  send("Error Domain=NSCocoaErrorDomain Code=");
  send("4099\n", 1);  // Different streams cannot complete one another's fields.
  assert(output().find("domain=") == std::string::npos);
  guest_errors_reset();
  send("4099\n");
  assert(output().find("domain=") == std::string::npos);

  clear();
  send("Error Domain=unknown.private.example Code=42\n");
  send("Error Domain=NSCocoaErrorDomainSuffix Code=42\n");
  send("Error Domain=NSCocoaErrorDomain Code=4099extra\n");
  send("Error Domain=NSCocoaErrorDomain Code=2147483648\n");
  send("Error Domain=NSCocoaErrorDomain Code=-2147483649\n");
  assert(output().find("domain=") == std::string::npos);
  send("Error Domain=NSOSStatusErrorDomain Code=-2147483648\n");
  assert(output().find("code=-2147483648") != std::string::npos);

  clear();
  std::string prefix = "email=person@example.invalid\nError Domain=NSURLErrorDomain Code=-12";
  std::string suffix = "02 UserInfo={credential=fixture-only}\n";
  memcpy(memory, prefix.data(), prefix.size());
  memcpy(memory + page, suffix.data(), suffix.size());
  auto* vec = reinterpret_cast<iovec*>(memory + page * 16);
  vec[0] = {memory, prefix.size()}; vec[1] = {memory + page, suffix.size()};
  assert(guest_errors_writev(2, vec, 2) == static_cast<ssize_t>(prefix.size() + suffix.size()));
  assert(output().find("domain=NSURLErrorDomain code=-1202") != std::string::npos);
  assert(output().find("credential") == std::string::npos && output().find("person@") == std::string::npos);

  clear();
  send(std::string(8192, 'x') + "Error Domain=NSCocoaErrorDomain Code=4099\n");
  assert(output().find("domain=") == std::string::npos);
  send("Error Domain=NSCocoaErrorDomain Code=4099\n");
  assert(output().find("code=4099") != std::string::npos);

  assert(guest_errors_write(2, nullptr, 0) == 0);
  assert(guest_errors_writev(2, nullptr, 0) == 0);
  assert(guest_errors_writev(2, vec, -1) == -1 && errno == EINVAL);
  assert(guest_errors_writev(2, vec, 1025) == -1 && errno == EINVAL);
  for (int i = 0; i < 1024; ++i) vec[i] = {nullptr, 0};
  assert(guest_errors_writev(2, vec, 1024) == 0);
  assert(guest_errors_write(2, reinterpret_cast<void*>(1), 1) == -1 && errno == EFAULT);
  char* inaccessible = memory + page * 24;
  assert(mprotect(inaccessible, page, PROT_NONE) == 0);
  assert(guest_errors_write(2, inaccessible, 8) == -1 && errno == EFAULT);
  assert(guest_errors_writev(2, reinterpret_cast<iovec*>(inaccessible), 1) == -1 && errno == EFAULT);
  assert(mprotect(inaccessible, page, PROT_READ | PROT_WRITE) == 0);
  assert(munmap(memory, size) == 0);
  close(kLogFd);
  puts("done: scoped guest errors, redaction, fragmentation, iovecs and EFAULT");
}
