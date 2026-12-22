# Muse for Ubuntu — build
# Works on Ubuntu 22.04+ (webkit2gtk-4.1) and older releases (4.0).

CC ?= cc
PKG_CONFIG ?= pkg-config

WEBKIT_PKG := $(shell $(PKG_CONFIG) --exists webkit2gtk-4.1 && echo webkit2gtk-4.1 || echo webkit2gtk-4.0)
PKGS := gtk+-3.0 $(WEBKIT_PKG)

# Baseline x86-64 only: no AVX/SSE4 requirement, so old CPUs
# (e.g. AMD Phenom X3) can run the binary.
ARCH := $(shell uname -m)
ifeq ($(ARCH),x86_64)
  ARCH_FLAGS := -march=x86-64 -mtune=generic
else
  ARCH_FLAGS :=
endif

CFLAGS ?= -O2
CFLAGS += -std=c11 -Wall -Wextra $(ARCH_FLAGS) \
          $(shell $(PKG_CONFIG) --cflags $(PKGS))
LDLIBS := $(shell $(PKG_CONFIG) --libs $(PKGS))

all: muse-ubuntu

muse-ubuntu: src/main.c
	$(CC) $(CFLAGS) -o $@ src/main.c $(LDLIBS)

clean:
	rm -f muse-ubuntu

.PHONY: all clean
