# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.22)
project(idroid LANGUAGES CXX ASM)

# Android arm64 only: configure with the NDK toolchain (scripts/build.sh).
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_options(-Wall -Wextra -Wno-unused-parameter -fno-exceptions -fno-rtti
                    -fno-stack-protector -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0)

# Guest callbacks execute host text with the guest's TLS and reserved x18.
# Atomic operations must not call host runtime dispatch helpers either.
set_source_files_properties(kernel/avc.cpp PROPERTIES COMPILE_OPTIONS "-ffixed-x18;-mno-outline-atomics")

set(IKERNEL_COMMON_SOURCES
  kernel/avc.cpp
  kernel/log.cpp
  kernel/guest_errors.cpp
  kernel/darwin.cpp
  kernel/cred.cpp
  kernel/vm.cpp
  kernel/loader.cpp
  kernel/pacga.cpp
  kernel/commpage.cpp
  kernel/counter.cpp
  kernel/path.cpp
  kernel/identity.cpp
  kernel/signals.cpp
  kernel/isa_compat.cpp
  kernel/entry.S
  kernel/trap.cpp
  kernel/bsd.cpp
  kernel/bsd_aio.cpp
  kernel/bsd_lock.cpp
  kernel/bsd_fd.cpp
  kernel/bsd_sysctl.cpp
  kernel/bsd_proc.cpp
  kernel/bsd_fs.cpp
  kernel/bsd_net.cpp
  kernel/bsd_if.cpp
  kernel/bsd_misc.cpp
  kernel/fileport.cpp
  kernel/codesign.cpp
  kernel/mach.cpp
  kernel/mig.cpp
  kernel/ipc.cpp
  kernel/iosurface.cpp
  kernel/scaler.cpp
  kernel/gpu.cpp
  kernel/shm.cpp
  kernel/sem.cpp
  kernel/proc.cpp
  kernel/memobj.cpp
  kernel/iokit.cpp
  kernel/battery.cpp
  kernel/sensors.cpp
  kernel/torch.cpp
  kernel/wifi.cpp
  kernel/hostlink.cpp
  kernel/threads.cpp
  kernel/kevent.cpp
)
add_executable(ikernel kernel/main.cpp ${IKERNEL_COMMON_SOURCES})
target_include_directories(ikernel PRIVATE kernel)
target_link_options(ikernel PRIVATE -static)

# Firmware-free regression for the IPC table and its MIG reply, on the device.
add_executable(portrefs EXCLUDE_FROM_ALL tests/host/portrefs.cpp ${IKERNEL_COMMON_SOURCES})
target_include_directories(portrefs PRIVATE kernel)
target_compile_options(portrefs PRIVATE -UNDEBUG)
target_link_options(portrefs PRIVATE -static)

add_executable(guest-errors-test EXCLUDE_FROM_ALL tests/host/guest-errors.cpp kernel/guest_errors.cpp kernel/log.cpp)
target_include_directories(guest-errors-test PRIVATE kernel)
target_compile_options(guest-errors-test PRIVATE -UNDEBUG)
target_link_options(guest-errors-test PRIVATE -static)
