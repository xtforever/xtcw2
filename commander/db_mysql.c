/* Lazy loader for the optional MySQL binding.
 *
 * commander_runner no longer links libmysqlclient directly.  The real
 * implementation lives in db_mysql.so and is loaded on the first db_query()
 * call, so LUI apps that never touch a database do not map OpenSSL,
 * libstdc++ and the MySQL client at startup.
 */

#include "db_mysql.h"

#include <dlfcn.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef int (*db_query_fn)(lua_State *);

static void *plugin_handle;
static db_query_fn plugin_query;
static char plugin_error[512];

static void *open_plugin(const char *path)
{
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

static void *load_plugin(void)
{
    void *h = open_plugin("db_mysql.so");
    char exe[PATH_MAX];
    ssize_t n;

    if (h) return h;

    n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n > 0) {
        char *slash;
        exe[n] = '\0';
        slash = strrchr(exe, '/');
        if (slash) {
            char path[PATH_MAX];
            *slash = '\0';
            snprintf(path, sizeof(path), "%s/db_mysql.so", exe);
            h = open_plugin(path);
            if (h) return h;
        }
    }

    snprintf(plugin_error, sizeof(plugin_error),
             "db_query: cannot load db_mysql.so: %s",
             dlerror() ? dlerror() : "not found");
    return NULL;
}

static int lazy_db_query(lua_State *L)
{
    if (!plugin_query) {
        plugin_handle = load_plugin();
        if (!plugin_handle) {
            lua_pushnil(L);
            lua_pushstring(L, plugin_error);
            return 2;
        }
        plugin_query = (db_query_fn)dlsym(plugin_handle, "db_mysql_query");
        if (!plugin_query) {
            snprintf(plugin_error, sizeof(plugin_error),
                     "db_query: db_mysql.so has no db_mysql_query symbol: %s",
                     dlerror() ? dlerror() : "unknown error");
            lua_pushnil(L);
            lua_pushstring(L, plugin_error);
            return 2;
        }
    }
    return plugin_query(L);
}

void db_mysql_register(lua_State *L)
{
    lua_register(L, "db_query", lazy_db_query);
}
