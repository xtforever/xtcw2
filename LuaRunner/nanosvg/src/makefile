CC ?= gcc
CFLAGS += -fPIC -I.

# nanosvg is header-only, but it needs an implementation file to create a library.
# We'll create a small C file that defines the implementation.

all: libnanosvg.a libnanosvg.so

nanosvg_impl.c:
	echo '#define NANOSVG_IMPLEMENTATION' > $@
	echo '#include "nanosvg.h"' >> $@
	echo '#define NANOSVGRAST_IMPLEMENTATION' >> $@
	echo '#include "nanosvgrast.h"' >> $@

libnanosvg.a: nanosvg_impl.o
	ar rcs $@ $^

libnanosvg.so: nanosvg_impl.o
	$(CC) -shared -Wl,-soname,libnanosvg.so -o $@ $^ -lm

install: libnanosvg.a libnanosvg.so
	mkdir -p $(incdir) $(libdir)
	cp -p *.h $(incdir)/
	cp -p libnanosvg.a libnanosvg.so $(libdir)/

clean:
	rm -f *.o *.a *.so nanosvg_impl.c
