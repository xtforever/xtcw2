CC ?= gcc
CFLAGS += -fPIC -fms-extensions -I. -Iutf8 -Iutf32 -I$(incdir) -I$(incdir)/xtcw

# List of core objects from the original makefile_library
OBJS = mls.o m_tool.o conststr.o m_table.o mapag_compat.o
OBJS += ptable.o
OBJS += rtable.o
OBJS += xutil.o
OBJS += ini_parse.tab.o ini_lex.lex.o ini_read2.o
OBJS += njson_parse.tab.o njson_lex.lex.o njson_read.o
OBJS += converters.o util.o xlayout.o wcreg2.o wcl_compat.o xprint2.o
OBJS += micro_vars.o form_parse.o parser_util.o communication.o socket_log.o
OBJS += theme.o theme_parse.o
OBJS += XCC.o long.o choosecol.o
OBJS += font.o ctx.o table256-crc16.o timer.o
OBJS += cp2.o slop4.o slopnet.o command-parser.o mrb.o
OBJS += svar2.o var5.o opts.o xt_error.o

LIB = libutils.a
SOLIB = libutils.so
SHLIB_LIBS = $(shell pkg-config --libs cairo cairo-xlib) -lXmu -lXft -lXrender -lXpm -lXext -lX11 -lXt -lm

all: $(LIB) $(SOLIB)

$(LIB): $(OBJS)
	ar rcs $@ $^

$(SOLIB): $(OBJS)
	$(CC) -shared -Wl,-soname,$(SOLIB) -Wl,-rpath,$(libdir) -o $@ $(OBJS) $(SHLIB_LIBS)

install: $(LIB) $(SOLIB)
	mkdir -p $(incdir)/xtcw $(libdir)
	cp -p *.h $(incdir)/xtcw/
	cp -p $(LIB) $(SOLIB) $(libdir)/

%.tab.c %.tab.h: %.y
	bison -d $<

%.lex.c %.lex.h: %.l
	flex -o$*.lex.c --header-file=$*.lex.h $<

# Dependencies for generated files
ini_lex.lex.o: ini_parse.tab.h
ini_read2.o: ini_lex.lex.o
njson_lex.lex.o: njson_parse.tab.h
njson_read.o: njson_lex.lex.o

clean:
	rm -f *.o *.a *.so *.tab.c *.tab.h *.lex.c *.lex.h
