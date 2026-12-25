CFLAGS ?= -O2
CFLAGS += -Wall -Wextra

ifeq ($(OS),Windows_NT)
  # make's default CC is "cc", which MinGW does not always ship.
  ifeq ($(origin CC),default)
    CC = gcc
  endif
  TARGET = morningtea.exe
  LDLIBS = -luser32
else
  UNAME := $(shell uname -s)
  TARGET = morningtea
  ifeq ($(UNAME),Darwin)
    LDLIBS = -framework ApplicationServices
  else ifeq ($(UNAME),Linux)
    LDLIBS = -lX11 -lXtst
    PREREQ = check-x11
  else
    $(error unsupported platform '$(UNAME)': morningtea supports macOS, Linux (X11) and Windows)
  endif
endif

all: $(TARGET)

$(TARGET): morningtea.c $(PREREQ)
	$(CC) $(CFLAGS) morningtea.c -o $@ $(LDFLAGS) $(LDLIBS)

# Linux only: fail early with a readable message if the X11/XTest headers are missing.
check-x11:
	@printf '#include <X11/Xlib.h>\n#include <X11/extensions/XTest.h>\n' | \
	  $(CC) -E -x c - >/dev/null 2>&1 || { \
	  echo "error: X11/XTest headers not found; install libx11-dev and libxtst-dev" >&2; \
	  echo "       (Fedora: libX11-devel libXtst-devel)" >&2; exit 1; }

clean:
	$(RM) morningtea morningtea.exe

.PHONY: all clean check-x11
