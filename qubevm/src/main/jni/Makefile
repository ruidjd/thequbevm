# Build static glib and libslirp for Android arm64-v8a

ANDROID_API ?= 30
BUILD_THREADS ?= $(shell nproc)
NDK_ROOT ?= $(ANDROID_HOME)/ndk/$(NDK_VERSION)

JNI_ROOT := $(CURDIR)
DEPS_DIR := $(JNI_ROOT)/deps-arm64
CROSS_FILE := $(DEPS_DIR)/android-arm64.ini

TOOLCHAIN := $(NDK_ROOT)/toolchains/llvm/prebuilt/linux-x86_64
SYSROOT := $(TOOLCHAIN)/sysroot
CC := $(TOOLCHAIN)/bin/aarch64-linux-android$(ANDROID_API)-clang
CXX := $(TOOLCHAIN)/bin/aarch64-linux-android$(ANDROID_API)-clang++
AR := $(TOOLCHAIN)/bin/llvm-ar
STRIP := $(TOOLCHAIN)/bin/llvm-strip

GLIB_SRC := $(JNI_ROOT)/glib
GLIB_BUILD := $(DEPS_DIR)/build-glib
GLIB_PREFIX := $(DEPS_DIR)/glib

SLIRP_SRC := $(JNI_ROOT)/libslirp
SLIRP_BUILD := $(DEPS_DIR)/build-slirp
SLIRP_PREFIX := $(DEPS_DIR)/libslirp

.PHONY: deps gen-cross config-glib glib config-libslirp libslirp clean

deps: glib libslirp
	@ls -la $(GLIB_PREFIX)/lib/libglib-2.0.a $(SLIRP_PREFIX)/lib/libslirp.a
	@mkdir -p ../assets/roms/etc/ && printf "nameserver 1.1.1.1\n\n" > ../assets/roms/etc/resolv.conf

gen-cross:
	@mkdir -p $(DEPS_DIR)
	@echo '[binaries]' > $(CROSS_FILE)
	@echo "c = '$(CC)'" >> $(CROSS_FILE)
	@echo "cpp = '$(CXX)'" >> $(CROSS_FILE)
	@echo "ar = '$(AR)'" >> $(CROSS_FILE)
	@echo "strip = '$(STRIP)'" >> $(CROSS_FILE)
	@echo "pkg-config = 'pkg-config'" >> $(CROSS_FILE)
	@echo '' >> $(CROSS_FILE)
	@echo '[built-in options]' >> $(CROSS_FILE)
	@echo "c_args = ['-fPIC', '-DANDROID']" >> $(CROSS_FILE)
	@echo "cpp_args = ['-fPIC', '-DANDROID']" >> $(CROSS_FILE)
	@echo '' >> $(CROSS_FILE)
	@echo '[host_machine]' >> $(CROSS_FILE)
	@echo "system = 'android'" >> $(CROSS_FILE)
	@echo "cpu_family = 'aarch64'" >> $(CROSS_FILE)
	@echo "cpu = 'aarch64'" >> $(CROSS_FILE)
	@echo "endian = 'little'" >> $(CROSS_FILE)
	@echo '' >> $(CROSS_FILE)
	@echo '[properties]' >> $(CROSS_FILE)
	@echo "pkg_config_libdir = '$(GLIB_PREFIX)/lib/pkgconfig:$(SYSROOT)/usr/lib/aarch64-linux-android/pkgconfig'" >> $(CROSS_FILE)

config-glib: gen-cross
	meson setup $(GLIB_BUILD) $(GLIB_SRC) \
		--cross-file $(CROSS_FILE) \
		--prefix=$(GLIB_PREFIX) \
		--default-library=static \
		--buildtype=release \
		-Dforce_fallback_for=pcre2,proxy-libintl \
		-Dtests=false \
		-Dinstalled_tests=false \
		-Dlibmount=disabled \
		-Dselinux=disabled \
		-Dxattr=false \
		-Dman-pages=disabled \
		-Ddocumentation=false \
		-Dgtk_doc=false \
		-Dintrospection=disabled \
		-Dnls=disabled \
		-Dlibelf=disabled \
		-Dsysprof=disabled \
		-Dglib_assert=false \
		-Dglib_checks=false \
		-Dforce_posix_threads=true

glib: config-glib
	ninja -C $(GLIB_BUILD) -j $(BUILD_THREADS)
	meson install -C $(GLIB_BUILD)

config-libslirp: glib
	PKG_CONFIG_LIBDIR=$(GLIB_PREFIX)/lib/pkgconfig \
	meson setup $(SLIRP_BUILD) $(SLIRP_SRC) \
		--cross-file $(CROSS_FILE) \
		--prefix=$(SLIRP_PREFIX) \
		--default-library=static \
		--buildtype=release

libslirp: config-libslirp
	ninja -C $(SLIRP_BUILD) -j $(BUILD_THREADS) libslirp.a
	@mkdir -p $(SLIRP_PREFIX)/lib $(SLIRP_PREFIX)/include/slirp
	cp -f $(SLIRP_BUILD)/libslirp.a $(SLIRP_PREFIX)/lib/
	cp -f $(SLIRP_SRC)/src/libslirp.h $(SLIRP_BUILD)/libslirp-version.h $(SLIRP_PREFIX)/include/slirp/

clean:
	-rm -rf $(DEPS_DIR)
