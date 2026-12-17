// SPDX-License-Identifier: GPL-3.0-or-later

// Opt-in, scoped NSError domain/code diagnostics. No message bodies are retained in logs.
#pragma once
#include <cstddef>
#include <cstdint>
#include <sys/types.h>
#include <sys/uio.h>

namespace idroid {
bool guest_errors_configure(const char* names);
bool guest_errors_configured();
bool guest_errors_for(const char* path);
void guest_errors_program(const char* path);
void guest_errors_reset();
bool guest_errors_active();
bool guest_errors_handles(int fd);
// Logs only bounded operation/type/class metadata, never request contents or key blobs.
void guest_errors_keychain_error(uint32_t selector, int32_t result, const void* request,
                                size_t size, int64_t key_class = -1);
ssize_t guest_errors_write(int fd, const void* bytes, size_t size);
ssize_t guest_errors_writev(int fd, const iovec* vectors, int count);
}  // namespace idroid
