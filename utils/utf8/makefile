# libutf8: stateless UTF-8 <-> Unicode code point primitives.
# Standalone, no dependency on mls or X11.

CC ?= gcc
CFLAGS ?= -Wall
CFLAGS += -fPIC -I.

SRCS = utf8.c
OBJS = $(SRCS:.c=.o)

LIB = libutf8.a
SOLIB = libutf8.so

all: $(LIB) $(SOLIB)

$(LIB): $(OBJS)
	ar rcs $@ $^

$(SOLIB): $(OBJS)
	$(CC) -shared -Wl,-soname,$(SOLIB) -Wl,-rpath,$(libdir) -o $@ $(OBJS)

install: $(LIB) $(SOLIB)
	mkdir -p $(incdir) $(libdir)
	cp -p *.h $(incdir)/
	cp -p $(LIB) $(SOLIB) $(libdir)/

clean:
	rm -f *.o *.a *.so
