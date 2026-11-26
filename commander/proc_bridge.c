/* Small process bridge for the desktop program manager.
 *
 * Legacy demos are launched as child processes.  The task manager polls
 * xtcw_process_status() and kills tasks with xtcw_kill().
 */
#include "proc_bridge.h"

#include <lauxlib.h>

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

int xtcw_spawn_lua(lua_State *L)
{
    const char *command = luaL_checkstring(L, 1);
    const char *cwd = luaL_optstring(L, 2, NULL);
    int want_health = lua_toboolean(L, 3);
    int pipefd[2] = { -1, -1 };
    pid_t pid;

    if (want_health && pipe(pipefd) != 0) {
        lua_pushnil(L);
        lua_pushstring(L, strerror(errno));
        return 2;
    }

    pid = fork();
    if (pid < 0) {
        int saved = errno;
        if (pipefd[0] >= 0) close(pipefd[0]);
        if (pipefd[1] >= 0) close(pipefd[1]);
        lua_pushnil(L);
        lua_pushstring(L, strerror(saved));
        return 2;
    }

    if (pid == 0) {
        /* New process group so the task manager can terminate the whole
         * demo tree (sh + commander_runner) with kill(-pid, ...). */
        setpgid(0, 0);
        signal(SIGPIPE, SIG_IGN);

        if (want_health) {
            char fdstr[32];
            close(pipefd[0]);
            snprintf(fdstr, sizeof(fdstr), "%d", pipefd[1]);
            setenv("XTCW_HEALTH_FD", fdstr, 1);
        } else {
            /* Never let an unmonitored child inherit the desktop's own
             * health pipe (or a stale value from the environment). */
            unsetenv("XTCW_HEALTH_FD");
        }

        if (cwd && *cwd && chdir(cwd) != 0) _exit(127);
        {
            char *argv[] = { (char *)"sh", (char *)"-c", (char *)command, NULL };
            execv("/bin/sh", argv);
        }
        _exit(127);
    }

    /* Also set it in the parent to close the fork/setpgid race. */
    setpgid(pid, pid);

    if (want_health) {
        int flags;
        close(pipefd[1]);
        flags = fcntl(pipefd[0], F_GETFL, 0);
        if (flags >= 0) fcntl(pipefd[0], F_SETFL, flags | O_NONBLOCK);
        /* Do not leak the read end into other spawned children. */
        fcntl(pipefd[0], F_SETFD, FD_CLOEXEC);
        lua_pushinteger(L, (lua_Integer)pid);
        lua_pushinteger(L, pipefd[0]);
        return 2;
    }

    lua_pushinteger(L, (lua_Integer)pid);
    lua_pushinteger(L, -1);
    return 2;
}

int xtcw_process_status_lua(lua_State *L)
{
    pid_t pid = (pid_t)luaL_checkinteger(L, 1);
    int status = 0;
    pid_t r;

    do {
        r = waitpid(pid, &status, WNOHANG);
    } while (r < 0 && errno == EINTR);

    if (r == 0) {
        lua_pushinteger(L, 1);   /* running */
        return 1;
    }
    if (r == pid) {
        int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        lua_pushinteger(L, 0);   /* exited */
        lua_pushinteger(L, code);
        return 2;
    }

    lua_pushinteger(L, -1);      /* already reaped / unknown */
    lua_pushstring(L, strerror(errno));
    return 2;
}

int xtcw_kill_lua(lua_State *L)
{
    pid_t pid = (pid_t)luaL_checkinteger(L, 1);
    int sig = (int)luaL_optinteger(L, 2, SIGTERM);

    if (kill(-pid, sig) == 0 || kill(pid, sig) == 0) {
        lua_pushboolean(L, 1);
        return 1;
    }
    lua_pushboolean(L, 0);
    lua_pushstring(L, strerror(errno));
    return 2;
}

int xtcw_health_read_lua(lua_State *L)
{
    int fd = (int)luaL_checkinteger(L, 1);
    char buf[64];
    ssize_t n;

    if (fd < 0) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "no health pipe");
        return 2;
    }

    do {
        n = read(fd, buf, sizeof(buf));
    } while (n < 0 && errno == EINTR);

    if (n > 0) {
        lua_pushboolean(L, 1);
        return 1;
    }
    if (n == 0) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "eof");
        return 2;
    }
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "no-data");
        return 2;
    }
    lua_pushboolean(L, 0);
    lua_pushstring(L, strerror(errno));
    return 2;
}

int xtcw_close_fd_lua(lua_State *L)
{
    int fd = (int)luaL_checkinteger(L, 1);
    if (fd >= 0) close(fd);
    lua_pushboolean(L, 1);
    return 1;
}
