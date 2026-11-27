CC ?= gcc
CFLAGS ?= -I../utils -I../include -I. -DMLS_DEBUG
CFLAGS += -fPIC -MMD -MP
LIBS = $(shell pkg-config --libs cairo) -lm

SRCS = scaled.c glue.c node.c token.c builder.c linebreak.c retex.c retex_doc.c renderer.c math_node.c math_layout.c backend_cairo.c backend_xpixmap.c svg_factory.c shaping.c hyphen.c
# OBJ is exported by the root makefile: `d` for debug (.od), empty otherwise.
OBJS = $(patsubst %.c,%.o$(OBJ),$(SRCS))
# -MMD names the dependency file after the output file with a .d suffix, so
# foo.od still produces foo.d.
DEPS = $(patsubst %.c,%.d,$(SRCS))

LIB = libretex.a
SOLIB = libretex.so

all: $(LIB) $(SOLIB)

# Header changes must rebuild all objects; the library is small and the
# extra rebuild is cheaper than an ABI mismatch.
$(OBJS): $(wildcard *.h)

%.o$(OBJ): %.c
	$(CC) $(CFLAGS) -c -o $@ $<

$(LIB): $(OBJS) $(MODE_STAMP)
	ar rcs $@ $(OBJS)

$(SOLIB): $(OBJS) $(MODE_STAMP)
	$(CC) -shared -Wl,-soname,$(SOLIB) -Wl,-rpath,$(libdir) -o $@ $(OBJS) $(LIBS) -L$(libdir) -lnanosvg -lutils -lutf32 -lutf8

install: $(LIB) $(SOLIB)
	mkdir -p $(incdir) $(libdir)
	cp -p *.h $(incdir)/
	cp -p $(LIB) $(SOLIB) $(libdir)/

-include $(DEPS)

clean:
	rm -f *.o *.od *.a *.so *.d
