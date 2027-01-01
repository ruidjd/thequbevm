# libvm.so: standalone Windows ARM64 engine, Android only
cmake_minimum_required(VERSION 3.18)
project(vm C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2 -Wall -Wno-unused-function -Wno-unused-parameter -fPIC")

set(VM_SOURCES
    core/classify.c
    core/dispatch.c
    core/exception.c
    core/machine.c
    core/memop.c
    core/mmu.c
    core/operands.c
    core/sysreg.c
    core/translate.c
    devices/acpi.c
    devices/fb_display.c
    devices/fb_display_android.c
    devices/fdt.c
    devices/fw_cfg.c
    devices/gicv3.c
    devices/hda.c
    devices/nvme.c
    devices/pcie.c
    devices/pflash.c
    devices/pl011.c
    devices/pl031.c
    devices/pl061.c
    devices/timer.c
    devices/usb_msc.c
    devices/virtio.c
    devices/virtio_gpu.c
    devices/virtio_blk.c
    devices/virtio_net.c
    devices/virt.c
    devices/xhci.c
    host/args.c
    host/audio_android.c
    host/disk.c
    host/qcow2.c
    host/vhd.c
    host/jit_region_android.c
    host/vm.c
    host/enter.S
    android/vm_jni.c
)

# mmu.c runs from translated code without saving guest SIMD registers
set_source_files_properties(core/mmu.c PROPERTIES COMPILE_OPTIONS "-mgeneral-regs-only")

add_library(vm SHARED ${VM_SOURCES})

target_include_directories(vm PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/devices"
    "${CMAKE_CURRENT_SOURCE_DIR}/host"
)

find_library(LOG_LIB log)
find_library(ANDROID_LIB android)
find_library(Z_LIB z)
find_library(AAUDIO_LIB aaudio)

# pthread is part of libc on Android
set(LIBSLIRP_DIR "" CACHE PATH "Path to NDK-built libslirp prefix (include/ and lib/libslirp.a)")
set(GLIB_DIR "" CACHE PATH "Path to NDK-built glib-2.0 prefix (lib/libglib-2.0.a)")
if(LIBSLIRP_DIR AND EXISTS "${LIBSLIRP_DIR}/lib/libslirp.a")
    target_sources(vm PRIVATE host/net_slirp.c)
    target_include_directories(vm PRIVATE "${LIBSLIRP_DIR}/include" "${LIBSLIRP_DIR}/include/slirp")
    target_link_libraries(vm "${LIBSLIRP_DIR}/lib/libslirp.a")
    if(GLIB_DIR AND EXISTS "${GLIB_DIR}/lib/libglib-2.0.a")
        target_link_libraries(vm "${GLIB_DIR}/lib/libglib-2.0.a")
        foreach(GLIB_DEP libpcre2-8.a libintl.a)
            if(EXISTS "${GLIB_DIR}/lib/${GLIB_DEP}")
                target_link_libraries(vm "${GLIB_DIR}/lib/${GLIB_DEP}")
            endif()
        endforeach()
    else()
        target_link_libraries(vm glib-2.0)
    endif()
else()
    target_sources(vm PRIVATE host/net_slirp_stub.c)
endif()

target_link_libraries(vm
    ${LOG_LIB}
    ${ANDROID_LIB}
    ${Z_LIB}
    ${AAUDIO_LIB}
    m
)

# Send stdout and stderr of the engine to logcat so the app log saves them
target_include_directories(vm PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/compat")
target_compile_options(vm PRIVATE
    "$<$<COMPILE_LANGUAGE:C>:SHELL:-include stdarg.h>"
    "$<$<COMPILE_LANGUAGE:C>:SHELL:-include qube_logutils.h>")
