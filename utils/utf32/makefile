# libutf32: UTF-32 code point array conversions and helpers.
# Depends on libutf8 for the single code point codec.

CC ?= gcc
CFLAGS ?= -Wall
CFLAGS += -fPIC -I. -I../utf8

SRCS = utf32.c
OBJS = $(SRCS:.c=.o)

LIB = libutf32.a
SOLIB = libutf32.so

all: $(LIB) $(SOLIB)

$(LIB): $(OBJS)
	ar rcs $@ $^

$(SOLIB): $(OBJS)
	$(CC) -shared -Wl,-soname,$(SOLIB) -Wl,-rpath,$(libdir) -o $@ $(OBJS) -L$(libdir) -Wl,-rpath,$(libdir) -lutf8

install: $(LIB) $(SOLIB)
	mkdir -p $(incdir) $(libdir)
	cp -p *.h $(incdir)/
	cp -p $(LIB) $(SOLIB) $(libdir)/

clean:
	rm -f *.o *.a *.so
