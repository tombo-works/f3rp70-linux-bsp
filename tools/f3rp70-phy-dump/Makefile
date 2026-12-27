# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 Tombo Works
#
# Standalone build Makefile for the f3rp70-phy-dump diagnostic CLI.
# Override CC, CFLAGS, LDFLAGS, PREFIX, and DESTDIR for cross-compilation.

CC ?= gcc
CFLAGS ?= -O2
TIME64_CPPFLAGS ?= -D_FILE_OFFSET_BITS=64 -D_TIME_BITS=64
CPPFLAGS ?=
LDFLAGS ?=
PREFIX ?= /usr
DESTDIR ?=

WARN_CFLAGS := -std=c11 -Wall -Wextra -Werror
UAPI_DIR ?= ../../drivers/f3rp70/f3rp70-phy-dump
INC_FLAGS := -I. -I$(UAPI_DIR)

TARGET := f3rp70-phy-dump
SRCS := \
	f3rp70_phy_dump_cli.c \
	f3rp70_phy_dump_args.c \
	f3rp70_phy_dump_sysfs.c \
	f3rp70_phy_dump_io.c
OBJS := $(SRCS:.c=.o)
HDRS := \
	f3rp70_phy_dump_args.h \
	f3rp70_phy_dump_internal.h \
	$(UAPI_DIR)/f3rp70_phy_dump_uapi.h

.PHONY: all install clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(WARN_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS)

%.o: %.c $(HDRS)
	$(CC) $(TIME64_CPPFLAGS) $(CPPFLAGS) $(INC_FLAGS) $(WARN_CFLAGS) $(CFLAGS) -c -o $@ $<

install: $(TARGET)
	install -D -m 0755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/$(TARGET)
	install -D -m 0644 completion/bash/f3rp70-phy-dump \
		$(DESTDIR)$(PREFIX)/share/bash-completion/completions/f3rp70-phy-dump
	install -D -m 0644 completion/zsh/_f3rp70-phy-dump \
		$(DESTDIR)$(PREFIX)/share/zsh/site-functions/_f3rp70-phy-dump

clean:
	rm -f $(TARGET) $(OBJS)
