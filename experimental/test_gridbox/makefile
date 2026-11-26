TARGET=test_gridbox

prefix      ?= ../../build
incdir      ?= $(prefix)/include
libdir      ?= $(prefix)/lib
plainc      ?= ../../plainc_widgets

CC = gcc
CFLAGS += -g -O0 -I$(incdir) -I$(incdir)/xtcw -I$(plainc) -I../utils -I/usr/include/freetype2
XORGLIB = -lXaw -lX11 -lXt -lXpm -lXext -lXmu -lXft -lfontconfig -lXrender -lm -lcairo
LOADLIBES = -L$(libdir) -Wl,-rpath,$(libdir) -Wl,--start-group -lxtcw -lretex -lnanosvg -lutils -lutf32 -lutf8 -Wl,--end-group $(XORGLIB)

ALL: $(TARGET)

$(TARGET): test_gridbox.o

clean:
	rm -f $(TARGET) *.o