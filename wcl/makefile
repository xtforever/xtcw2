CC ?= gcc
CFLAGS += -I. -I../utils

SRCS = MapAg.c syntax.c Table.c TableLoc.c TableVec.c WcActCB.c WcConvert.c WcCreate.c WcInvoke.c WcLateBind.c WcLoadRes.c WcName.c WcReg.c WcRegXt.c WcSetValue.c WcTemplate.c WcWarn.c Xp.c
# OBJ is exported by the root makefile: `d` for debug (.od), empty otherwise.
OBJS = $(patsubst %.c,%.o$(OBJ),$(SRCS))

LIB = libwcl.a

all: $(LIB)

%.o$(OBJ): %.c
	$(CC) $(CFLAGS) -c -o $@ $<

$(LIB): $(OBJS) $(MODE_STAMP)
	ar rcs $@ $(OBJS)

install: $(LIB)
	mkdir -p $(incdir)/xtcw $(libdir)
	cp -p *.h $(incdir)/xtcw/
	cp -p $(LIB) $(libdir)/

clean:
	rm -f *.o *.od *.a
