VPATH=../utils
prefix      ?= ../build
exec_prefix ?= $(prefix)
bindir      ?= $(exec_prefix)/bin
libdir      ?= $(exec_prefix)/lib
incdir      ?= $(prefix)/include
srcdir      ?= $(prefix)/source
docdir      ?= $(prefix)/doc
libexecdir  ?= $(exec_prefix)/libexec
PKGDATADIR  ?= $(prefix)/etc/xtcw


# Build mode. When driven from the root makefile, debug_enable and CFLAGS are
# exported (debug = -g -DMLS_DEBUG -O0, release = -O3). Standalone builds of
# commander/ default to debug for backward compatibility; always prefer building
# from the repository root so that the toolkit libraries and commander_runner
# use the same MLS_DEBUG setting (mixing them crashes at runtime).
debug_enable ?= 1

CC = gcc
CFLAGS += -Wall -D_GNU_SOURCE -fPIC -fms-extensions
CFLAGS += -I$(incdir) -I$(incdir)/xtcw -I/usr/include/freetype2 -I/usr/local/include/freetype2 -I. -I../utils -Ixtcw

ifeq ($(debug_enable),1)
CFLAGS += -g -O0 -DMLS_DEBUG -fsanitize=address -fno-omit-frame-pointer
else
CFLAGS += -O3
endif

LOADLIBES=-L$(libdir) -Wl,-rpath,$(libdir) -lxtcw -lretex -lnanosvg -lutils -lutf32 -lutf8 -lm

# Prefer a system-wide lua5.3 development package. If pkg-config cannot find
# one, fall back to the local prefix created by extracting liblua5.3-dev into
# build/lua5.3 (see build/lua5.3/usr/lib/x86_64-linux-gnu/pkgconfig/lua5.3.pc).
LUA_MULTIARCH ?= $(shell gcc -dumpmachine)
LUA_PC_DIR ?= $(CURDIR)/../build/lua5.3/usr/lib/$(LUA_MULTIARCH)/pkgconfig
LUA_CFLAGS=$(shell pkg-config --cflags lua5.3 2>/dev/null || PKG_CONFIG_PATH=$(LUA_PC_DIR) pkg-config --cflags lua5.3 2>/dev/null)
LUA_LIBS=$(shell pkg-config --libs lua5.3 2>/dev/null || PKG_CONFIG_PATH=$(LUA_PC_DIR) pkg-config --libs lua5.3 2>/dev/null)
MYSQL_CFLAGS=$(shell pkg-config --cflags mysqlclient 2>/dev/null || echo -I/usr/include/mysql)
MYSQL_LIBS=$(shell pkg-config --libs mysqlclient 2>/dev/null || echo -lmysqlclient)
XORGLIB=-lXaw -lX11 -lXt -lXpm -lXext -lXmu -lXft -lfontconfig -lXrender -lm -lutil -ldl -lcairo $(shell pkg-config --libs harfbuzz freetype2 fontconfig)
CFLAGS += $(LUA_CFLAGS) $(MYSQL_CFLAGS) -I../LuaRunner

T=commander_runner
# mls/m_tool now come from libutils.so (vendored upstream implementation).
D=ctx.o$(OBJ)
ALL: ${T} db_mysql.so

${T}: ${D}

# Debug builds use .od objects; OBJ is exported by the root makefile.
%.o$(OBJ): %.c
	$(CC) $(CFLAGS) -c -o $@ $<

# Rule to generate SWIG wrapper
../LuaRunner/luaxt_wrap.c: ../LuaRunner/luaxt.i ../LuaRunner/luaxt.c
	swig -lua -o $@ $<

# Depend on the toolkit archives so a rebuilt widget library forces a relink.
COMMANDER_LIBS=$(libdir)/libxtcw.so $(libdir)/libutils.so $(libdir)/libretex.so $(libdir)/libnanosvg.so $(libdir)/libutf32.so $(libdir)/libutf8.so

db_mysql.so: db_mysql_impl.o$(OBJ) $(MODE_STAMP)
	$(CC) -shared -Wl,-soname,db_mysql.so -Wl,-rpath,$(libdir) -o $@ $(filter %.o$(OBJ),$^) $(LUA_LIBS) $(MYSQL_LIBS)

# MODE_STAMP forces a relink when debug_enable changes, so a debug host is
# never linked against production libraries (and vice versa).
commander_runner: commander_runner.o$(OBJ) task_manager.o$(OBJ) lua_task_bindings.o$(OBJ) lua_bridge.o$(OBJ) xt_bridge.o$(OBJ) proc_bridge.o$(OBJ) lifecycle.o$(OBJ) file_ops.o$(OBJ) script_process.o$(OBJ) db_mysql.o$(OBJ) ../LuaRunner/luaxt.o$(OBJ) ../LuaRunner/luaxt_wrap.o$(OBJ) $(COMMANDER_LIBS) $(MODE_STAMP)
	$(CC) $(CFLAGS) -o $@ $(filter %.o$(OBJ),$^) $(LOADLIBES) $(LUA_LIBS) $(XORGLIB) -lpthread

clean:
	-${RM} *.o *.od ${T} db_mysql.so
	rm -f ../LuaRunner/luaxt.o ../LuaRunner/luaxt.od ../LuaRunner/luaxt_wrap.o ../LuaRunner/luaxt_wrap.od ../LuaRunner/luaxt_wrap.c
