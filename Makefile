# FNAF 1 UEFI port - build system.
#
# Two builds from one command:
#   make uefi  -> build/BOOTX64.EFI  (x86-64 PE32+ EFI application)
#   make host  -> build/host/*       (native build for the tests)
#   make test  -> run the host test suite
#
# Toolchain: clang 18 + lld-link, target x86_64-unknown-windows,
# -ffreestanding -fshort-wchar, subsystem EFI_APPLICATION. UEFI headers
# come from the EDK2 tree (MdePkg), which is BSD-2-Clause-Patent.
# See docs/BUILD.md for the rationale and for the alternative toolchains
# that were considered.

SHELL := /bin/bash

# --------------------------------------------------------------------
# Configuration
# --------------------------------------------------------------------

TARGET       := x86_64-unknown-windows
CLANG        ?= clang
CLANGXX      ?= clang++
LLD_LINK     ?= lld-link
PYTHON       ?= python3

EDK2_DIR     ?= ../edk2
EDK2_INCLUDE := $(EDK2_DIR)/MdePkg/Include

BUILD_DIR    := build
HOST_DIR     := $(BUILD_DIR)/host
UEFI_DIR     := $(BUILD_DIR)/uefi

# Strict flags required by the spec.
COMMON_CFLAGS := -std=c17 -Wall -Wextra -Werror -Wno-unused-parameter \
                 -Wno-override-init -fno-strict-aliasing -fwrapv \
                 -Wvla -Wundef -Wpointer-arith \
                 -Wcast-align -Wwrite-strings -Wredundant-decls

# Stage 3a: FNAF_RENDER_SCALAR=1 forces the scalar reference implementation
# (no SSE2 optimizations). Used to validate optimized paths pixel-for-pixel.
FNAF_RENDER_SCALAR ?= 0
ifeq ($(FNAF_RENDER_SCALAR),1)
RENDER_DEFINE := -DFNAF_RENDER_SCALAR=1
else
RENDER_DEFINE := -DFNAF_RENDER_SCALAR=0
endif

UEFI_CFLAGS  := --target=$(TARGET) $(COMMON_CFLAGS) -Wno-microsoft-include -Wno-macro-redefined -ffreestanding \
		-I../OpenCorePkg/Include \
		-fshort-wchar -fno-stack-protector -mno-red-zone \
		-fno-builtin -fno-asynchronous-unwind-tables \
		-fno-unwind-tables -fomit-frame-pointer \
		-mno-avx \
		-O2 -g0 -I$(EDK2_INCLUDE) -I$(EDK2_INCLUDE)/X64 \
		-I$(EDK2_INCLUDE)/IndustryStandard -I$(EDK2_INCLUDE)/Protocol \
		-I$(EDK2_INCLUDE)/Guid -I$(EDK2_INCLUDE)/Library \
		-I$(EDK2_INCLUDE)/Pi -Isrc/platform -Isrc/platform/include -Isrc/core/include \
		-Isrc/render/include -Isrc/gfx/include -Isrc/audio/include \
		$(RENDER_DEFINE)

HOST_CFLAGS  := $(COMMON_CFLAGS) -O2 -g -mno-avx -Isrc/platform -Isrc/platform/include \
                -Isrc/core/include -Isrc/render/include -Isrc/gfx/include \
                -Isrc/audio/include \
		$(RENDER_DEFINE)

# --------------------------------------------------------------------
# Sources
# --------------------------------------------------------------------

# Portable code: no platform calls, no #ifdefs.
CORE_SRCS := $(wildcard src/core/*.c)
RENDER_SRCS := $(wildcard src/render/*.c)
GFX_SRCS := $(wildcard src/gfx/*.c)
AUDIO_SRCS := $(wildcard src/audio/*.c)

PORTABLE_SRCS := $(CORE_SRCS) $(RENDER_SRCS) $(GFX_SRCS) \
                 $(filter-out src/audio/fnaf_audio_uefi.c,$(AUDIO_SRCS))

# Platform backends. The two host programs have their own main(), so they
# are not part of the shared object list.
# Platform backends.
UEFI_SRCS := $(wildcard src/platform/uefi/*.c) $(wildcard src/audio/fnaf_audio_uefi.c)
HOST_SRCS := $(filter-out src/platform/host/golden_main.c src/platform/host/host_main.c, \
               $(wildcard src/platform/host/*.c))

# --------------------------------------------------------------------
# UEFI build
# --------------------------------------------------------------------

UEFI_OBJS := $(patsubst %.c,$(UEFI_DIR)/%.obj,$(PORTABLE_SRCS) $(UEFI_SRCS))
UEFI_DEPS := $(UEFI_OBJS:.obj=.d)

# The freestanding runtime provides the few libc symbols clang emits.
UEFI_RUNTIME := src/platform/uefi/fnaf_libc.c

UEFI_LDFLAGS := /entry:EfiMain /subsystem:efi_application /machine:x64 \
                /nodefaultlib /Brepro /dynamicbase \
                /merge:.rdata=.text /merge:.data=.text \
                /out:$(BUILD_DIR)/BOOTX64.EFI

.PHONY: all uefi host test clean qemu tools reference

all: uefi host reference

uefi: $(BUILD_DIR)/BOOTX64.EFI

$(BUILD_DIR)/BOOTX64.EFI: $(UEFI_OBJS)
	@mkdir -p $(dir $@)
	$(LLD_LINK) $(UEFI_LDFLAGS) $^

$(UEFI_DIR)/%.obj: %.c
	@mkdir -p $(dir $@)
	$(CLANG) $(UEFI_CFLAGS) -MMD -MP -c $< -o $@

# --------------------------------------------------------------------
# Host build (tests, golden trace comparison, frame dumps)
# --------------------------------------------------------------------

HOST_OBJS := $(patsubst %.c,$(HOST_DIR)/%.obj,$(PORTABLE_SRCS) $(HOST_SRCS))
HOST_DEPS := $(HOST_OBJS:.obj=.d)

HOST_PROGRAMS := $(HOST_DIR)/fnaf_golden $(HOST_DIR)/fnaf_host $(HOST_DIR)/fnaf_render_office \
                $(HOST_DIR)/fnaf_test_mixer

host: $(HOST_PROGRAMS)

# --------------------------------------------------------------------
# The golden generator of the reference
#
# The reference project is read-only and is never modified: its logic
# files are compiled as they are, together with a thin harness that prints
# the same trace the port prints. If the reference does not compile without
# changes, the build stops here and says so.
# --------------------------------------------------------------------

REFERENCE_DIR ?= ../FNAF1-Recomp-proj/FNAF1-Recomp-proj
REFERENCE_SRCS := $(REFERENCE_DIR)/src/Game.cpp \
                  $(REFERENCE_DIR)/src/GameTimer.cpp \
                  $(REFERENCE_DIR)/src/NightConfig.cpp \
                  $(REFERENCE_DIR)/src/AnimatronicAI.cpp \
                  $(REFERENCE_DIR)/src/PowerSystem.cpp \
                  $(REFERENCE_DIR)/src/DoorSystem.cpp \
                  $(REFERENCE_DIR)/src/CameraSystem.cpp \
                  $(REFERENCE_DIR)/src/Room.cpp

REFERENCE_GOLDEN := $(HOST_DIR)/fnaf_golden_reference

$(REFERENCE_GOLDEN): tools/golden_reference.cpp $(REFERENCE_SRCS)
	@mkdir -p $(dir $@)
	$(CLANGXX) -std=c++11 -O1 -w -I$(REFERENCE_DIR)/include \
	    tools/golden_reference.cpp $(REFERENCE_SRCS) -o $@

reference: $(REFERENCE_GOLDEN)

$(HOST_DIR)/fnaf_golden: $(HOST_OBJS) $(HOST_DIR)/src/platform/host/golden_main.obj
	@mkdir -p $(dir $@)
	$(CLANG) $(HOST_CFLAGS) $^ -o $@

$(HOST_DIR)/fnaf_test_mixer: $(HOST_OBJS) $(HOST_DIR)/tests/test_mixer.obj
	@mkdir -p $(dir $@)
	$(CLANG) $(HOST_CFLAGS) $^ -o $@

$(HOST_DIR)/fnaf_render_office: $(HOST_OBJS) $(HOST_DIR)/tests/render_office.obj
	@mkdir -p $(dir $@)
	$(CLANG) $(HOST_CFLAGS) $^ -o $@

$(HOST_DIR)/fnaf_host: $(HOST_OBJS) $(HOST_DIR)/src/platform/host/host_main.obj
	@mkdir -p $(dir $@)
	$(CLANG) $(HOST_CFLAGS) $^ -o $@

$(HOST_DIR)/%.obj: %.c
	@mkdir -p $(dir $@)
	$(CLANG) $(HOST_CFLAGS) -MMD -MP -c $< -o $@

# --------------------------------------------------------------------
# Tests
# --------------------------------------------------------------------

test: host reference
	@$(PYTHON) tests/run_tests.py

qemu: uefi
	@./run_qemu.sh

clean:
	rm -rf $(BUILD_DIR)

-include $(UEFI_DEPS)
-include $(HOST_DEPS)
