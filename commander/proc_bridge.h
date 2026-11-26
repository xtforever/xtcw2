#ifndef PROC_BRIDGE_H
#define PROC_BRIDGE_H

#include <lua.h>

int xtcw_spawn_lua(lua_State *L);
int xtcw_process_status_lua(lua_State *L);
int xtcw_kill_lua(lua_State *L);
int xtcw_health_read_lua(lua_State *L);
int xtcw_close_fd_lua(lua_State *L);

#endif
