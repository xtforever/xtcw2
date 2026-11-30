CC ?= gcc
CFLAGS += -fPIC -fms-extensions -I. -Iutf8 -Iutf32 -I$(incdir) -I$(incdir)/xtcw
# Vendored upstream mls (mls_full.h) and the historic single-threaded ABI.
CFLAGS += -I../third_party/mls -DMLS_THREAD_SAFE=0

# List of core objects from the original makefile_library.  OBJ is exported by
# the root makefile: `d` for debug (.od), empty for production (.o).
# mls.c now contains the full upstream implementation (including m_tool and
# conststr); the historic m_tool.c/conststr.c are no longer compiled.
OBJS = mls.o$(OBJ) m_table.o$(OBJ) mapag_compat.o$(OBJ)
OBJS += ptable.o$(OBJ)
OBJS += rtable.o$(OBJ)
OBJS += xutil.o$(OBJ)
OBJS += ini_parse.tab.o$(OBJ) ini_lex.lex.o$(OBJ) ini_read2.o$(OBJ)
OBJS += njson_parse.tab.o$(OBJ) njson_lex.lex.o$(OBJ) njson_read.o$(OBJ)
OBJS += converters.o$(OBJ) util.o$(OBJ) xlayout.o$(OBJ) wcreg2.o$(OBJ) wcl_compat.o$(OBJ) xprint2.o$(OBJ)
OBJS += micro_vars.o$(OBJ) form_parse.o$(OBJ) parser_util.o$(OBJ) communication.o$(OBJ) socket_log.o$(OBJ)
OBJS += theme.o$(OBJ) theme_parse.o$(OBJ)
OBJS += XCC.o$(OBJ) long.o$(OBJ) choosecol.o$(OBJ)
OBJS += font.o$(OBJ) ctx.o$(OBJ) table256-crc16.o$(OBJ) timer.o$(OBJ)
OBJS += cp2.o$(OBJ) slop4.o$(OBJ) slopnet.o$(OBJ) command-parser.o$(OBJ) mrb.o$(OBJ)
OBJS += svar2.o$(OBJ) var5.o$(OBJ) opts.o$(OBJ) xt_error.o$(OBJ)

LIB = libutils.a
SOLIB = libutils.so
SHLIB_LIBS = $(shell pkg-config --libs cairo cairo-xlib) -lXmu -lXft -lXrender -lXpm -lXext -lX11 -lXt -lpthread -ldl -lm

all: $(LIB) $(SOLIB)

# MODE_STAMP changes only when the root makefile switches debug/production, so
# the archive is rebuilt from the selected mode's objects instead of reusing an
# archive built from the other mode.
$(LIB): $(OBJS) $(MODE_STAMP)
	ar rcs $@ $(OBJS)

$(SOLIB): $(OBJS) $(MODE_STAMP)
	$(CC) -shared -Wl,-soname,$(SOLIB) -Wl,-rpath,$(libdir) -o $@ $(OBJS) $(SHLIB_LIBS)

install: $(LIB) $(SOLIB)
	mkdir -p $(incdir)/xtcw $(libdir)
	cp -p *.h $(incdir)/xtcw/
	cp -p ../third_party/mls/mls_full.h $(incdir)/xtcw/
	cp -p $(LIB) $(SOLIB) $(libdir)/

%.tab.c %.tab.h: %.y
	bison -d $<

%.lex.c %.lex.h: %.l
	flex -o$*.lex.c --header-file=$*.lex.h $<

# Debug builds use .od objects (see the root makefile).
%.o$(OBJ): %.c
	$(CC) $(CFLAGS) -c -o $@ $<

# Dependencies for generated files
ini_lex.lex.o$(OBJ): ini_parse.tab.h
ini_read2.o$(OBJ): ini_lex.lex.o$(OBJ)
njson_lex.lex.o$(OBJ): njson_parse.tab.h
njson_read.o$(OBJ): njson_lex.lex.o$(OBJ)

clean:
	rm -f *.o *.od *.a *.so *.tab.c *.tab.h *.lex.c *.lex.h
