#ifndef DB_MYSQL_H
#define DB_MYSQL_H

#include <lua.h>

/* Registers the lazy db_query() binding in the given Lua state. */
void db_mysql_register(lua_State *L);

/* Entry point exported by the db_mysql.so plugin. */
int db_mysql_query(lua_State *L);

#endif
