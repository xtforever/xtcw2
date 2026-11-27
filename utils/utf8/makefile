# libutf8: stateless UTF-8 <-> Unicode code point primitives.
# Standalone, no dependency on mls or X11.

CC ?= gcc
CFLAGS ?= -Wall
CFLAGS += -fPIC -I.

SRCS = utf8.c
# OBJ is exported by the root makefile: `d` for debug (.od), empty otherwise.
OBJS = $(patsubst %.c,%.o$(OBJ),$(SRCS))

LIB = libutf8.a
SOLIB = libutf8.so

all: $(LIB) $(SOLIB)

$(LIB): $(OBJS) $(MODE_STAMP)
	ar rcs $@ $(OBJS)

$(SOLIB): $(OBJS) $(MODE_STAMP)
	$(CC) -shared -Wl,-soname,$(SOLIB) -Wl,-rpath,$(libdir) -o $@ $(OBJS)

%.o$(OBJ): %.c
	$(CC) $(CFLAGS) -c -o $@ $<

install: $(LIB) $(SOLIB)
	mkdir -p $(incdir) $(libdir)
	cp -p *.h $(incdir)/
	cp -p $(LIB) $(SOLIB) $(libdir)/

clean:
	rm -f *.o *.od *.a *.so
