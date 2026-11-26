CC ?= gcc
CFLAGS ?= -I../utils -I../include -I. -DMLS_DEBUG
CFLAGS += -fPIC -MMD -MP
LIBS = $(shell pkg-config --libs cairo) -lm

SRCS = scaled.c glue.c node.c token.c builder.c linebreak.c retex.c renderer.c math_node.c math_layout.c backend_cairo.c backend_xpixmap.c svg_factory.c shaping.c hyphen.c
OBJS = $(SRCS:.c=.o)
DEPS = $(OBJS:.o=.d)

LIB = libretex.a
SOLIB = libretex.so

all: $(LIB) $(SOLIB)

# Header changes must rebuild all objects; the library is small and the
# extra rebuild is cheaper than an ABI mismatch.
$(OBJS): $(wildcard *.h)

$(LIB): $(OBJS)
	ar rcs $@ $^

$(SOLIB): $(OBJS)
	$(CC) -shared -Wl,-soname,$(SOLIB) -Wl,-rpath,$(libdir) -o $@ $(OBJS) $(LIBS) -L$(libdir) -lnanosvg -lutils -lutf32 -lutf8

install: $(LIB) $(SOLIB)
	mkdir -p $(incdir) $(libdir)
	cp -p *.h $(incdir)/
	cp -p $(LIB) $(SOLIB) $(libdir)/

-include $(DEPS)

clean:
	rm -f *.o *.a *.so *.d
