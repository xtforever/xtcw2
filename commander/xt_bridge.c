#include "lua_bridge.h"
#include "luaxt.h"
#include <X11/Intrinsic.h>
#include <X11/StringDefs.h>
#include <X11/IntrinsicP.h>
#include <X11/ConstrainP.h>
#include <X11/Shell.h>
#include "wcl_compat.h"
#include "xtcw/KaroEd.h"
#include "mls.h"
#include "xt_error.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The main desktop shell.  New app shells are created as siblings. */
extern Widget TopLevel;

/* Widget name registry for Lua-created widgets */
static int widget_registry = 0;  /* List of (name, widget) pairs */

/* Register a widget by name */
static void register_widget(const char *name, Widget w) {
    if (!widget_registry) {
        widget_registry = m_create(10, sizeof(char*));
    }
    /* Reuse an existing slot when an app is reopened and its widget names
     * (e.g. clock_time) are created again.  Appending would leave a stale
     * destroyed pointer as the first match for name-based lookups. */
    for (int i = 0; i < m_len(widget_registry); i += 2) {
        char **stored_name = (char**)mls(widget_registry, i);
        if (stored_name && *stored_name && strcmp(*stored_name, name) == 0) {
            Widget *stored_widget = (Widget*)mls(widget_registry, i + 1);
            if (stored_widget) *stored_widget = w;
            return;
        }
    }
    char *name_dup = strdup(name);
    m_put(widget_registry, &name_dup);
    m_put(widget_registry, &w);
}

/* Find widget by name in registry */
static Widget find_widget_in_registry(const char *name) {
    if (!widget_registry) return NULL;
    for (int i = 0; i < m_len(widget_registry); i += 2) {
        char **stored_name = (char**)mls(widget_registry, i);
        if (stored_name && *stored_name && strcmp(*stored_name, name) == 0) {
            Widget *w = (Widget*)mls(widget_registry, i + 1);
            return w ? *w : NULL;
        }
    }
    return NULL;
}

/* Free the name copies and the registry list at shutdown.  The registry is a
 * process-lifetime cache; widgets themselves are owned by Xt. */
void xt_bridge_cleanup(void) {
    if (!widget_registry) return;
    for (int i = 0; i < m_len(widget_registry); i += 2) {
        char **stored_name = (char**)mls(widget_registry, i);
        if (stored_name && *stored_name) {
            free(*stored_name);
            *stored_name = NULL;
        }
    }
    m_free(widget_registry);
    widget_registry = 0;
}

const char *luastring(lua_State *L, int i) {
    return (const char*)lua_tostring(L, i);
}

void luatable_to_strings(lua_State *L, int index, int max, int ret_str) {
    char *s;
    lua_pushnil(L);
    while (lua_next(L, index) != 0) {
        s = (char*)luastring(L, -2);
        m_put(ret_str, &s);
        s = (char*)luastring(L, -1);
        m_put(ret_str, &s);
        lua_pop(L, 1);
    }
}

int app_arg_lua(lua_State *L, int index, int max, int ret_str) {
    if (index > max) return 0;
    if (lua_istable(L, index)) {
        luatable_to_strings(L, index, max, ret_str);
    } else if (lua_isstring(L, index)) {
        char *s = (char*)luastring(L, index);
        m_put(ret_str, &s);
    }
    return index + 1;
}

static void app_arg_typed(int args, const char *key, lua_State *L, int val_idx) {
    XtTypedArg *arg = m_add(args);
    arg->name = (char*)key;
    if (lua_isboolean(L, val_idx)) {
        arg->type = XtRBoolean;
        arg->value = (XtArgVal)(long)lua_toboolean(L, val_idx);
        arg->size = sizeof(Boolean);
    } else if (lua_type(L, val_idx) == LUA_TNUMBER) {
        arg->type = XtRInt;
        arg->value = (XtArgVal)(long)lua_tointeger(L, val_idx);
        arg->size = sizeof(int);
    } else {
        const char *val = lua_tostring(L, val_idx);
        arg->type = XtRString;
        arg->value = (XtArgVal)val;
        arg->size = strlen(val) + 1;
    }
}

static void luatable_to_args(int args, lua_State *L, int table_index, int max) {
    lua_pushnil(L);
    while (lua_next(L, table_index) != 0) {
        app_arg_typed(args, lua_tostring(L, -2), L, -1);
        lua_pop(L, 1);
    }
}

static int luaarg_to_args(int args, lua_State *L, int index, int max) {
    if (lua_istable(L, index)) {
        luatable_to_args(args, L, index, max);
        return 1;
    }
    if (index < max && lua_isstring(L, index)) {
        app_arg_typed(args, lua_tostring(L, index), L, index + 1);
        return 2;
    }
    return 0;
}

Widget luaarg_to_widget(lua_State *L, int index) {
    Widget w;
    if (lua_isuserdata(L, index)) {
        w = lua_touserdata(L, index);
        if (w == NULL) {
            fprintf(stderr, "first arg is empty userdata, not a widget\n");
        }
        return w;
    }
    const char *s = luastring(L, index);
    if (s == NULL) {
        fprintf(stderr, "arg %d must be string or userdata\n", index);
        return NULL;
    }
    /* First check our registry for Lua-created widgets */
    w = find_widget_in_registry(s);
    if (w != NULL) {
        return w;
    }
    /* Fall back to the minimal name registry. */
    w = lui_widget_by_name(s);
    if (w == NULL) {
        fprintf(stderr, "widget '%s' not found\n", s);
    }
    return w;
}

static void GetAllResourcesForChild(Widget parent, WidgetClass child_class, XtResourceList *res_list, Cardinal *number) {
    XtInitializeWidgetClass(child_class);
    XtGetResourceList(child_class, res_list, number);
    if (parent && XtIsConstraint(parent)) {
        WidgetClass parent_class = XtClass(parent);
        XtInitializeWidgetClass(parent_class);
        XtResourceList constraint = NULL;
        Cardinal num_constraint = 0;
        XtGetConstraintResourceList(parent_class, &constraint, &num_constraint);
        if (num_constraint > 0) {
            *res_list = (XtResourceList)XtRealloc((char*)*res_list,
                (Cardinal)((*number + num_constraint) * sizeof(XtResource)));
            XtResourceList res = *res_list + *number;
            XtResourceList src = constraint;
            for (Cardinal temp = num_constraint; temp != 0; temp--)
                *res++ = *src++;
            *number += num_constraint;
        }
        /* XtGetConstraintResourceList allocates a copy that the caller owns. */
        if (constraint) XtFree((char*)constraint);
    }
}

static int TypedArgToArg(Widget widget, XtTypedArgList typed_arg, ArgList arg_return,
                          XtResourceList resources, Cardinal num_resources, ArgList memory_return) {
    String to_type = NULL;
    XrmValue from_val, to_val;
    if (widget == NULL) {
        return 0;
    }
    for (; num_resources--; resources++) {
        if (strcmp(typed_arg->name, resources->resource_name) == 0) {
            to_type = resources->resource_type;
            break;
        }
    }
    if (to_type == NULL) {
        /* Not found in child or parent constraint resources.
           Try passing as a raw string arg — XtCreateWidget may handle
           constraint resources itself if the parent is a Constraint widget. */
        arg_return->name = typed_arg->name;
        memory_return->value = (XtArgVal)NULL;
        if (strcmp(typed_arg->type, XtRString) == 0) {
            arg_return->value = (XtArgVal)typed_arg->value;
        } else if (strcmp(typed_arg->type, XtRInt) == 0) {
            arg_return->value = (XtArgVal)typed_arg->value;
        } else if (strcmp(typed_arg->type, XtRBoolean) == 0) {
            arg_return->value = (XtArgVal)typed_arg->value;
        } else {
            /* For unknown types, try passing as string and let Xt convert */
            arg_return->value = (XtArgVal)typed_arg->value;
        }
        return 1;
    }
    to_val.addr = NULL;
    from_val.size = typed_arg->size;
    if ((strcmp(typed_arg->type, XtRString) == 0) || ((unsigned)typed_arg->size > sizeof(XtArgVal))) {
        from_val.addr = (XPointer)typed_arg->value;
    } else {
        from_val.addr = (XPointer)&typed_arg->value;
    }
    XtConvertAndStore(widget, typed_arg->type, &from_val, to_type, &to_val);
    if (to_val.addr == NULL) {
        fprintf(stderr, "Type conversion failed\n");
        return 0;
    }
    arg_return->name = typed_arg->name;
    memory_return->value = (XtArgVal)NULL;
    if (strcmp(to_type, XtRString) == 0) {
        arg_return->value = (XtArgVal)to_val.addr;
    } else if (strcmp(to_type, XtRCallback) == 0) {
        /* The converter returns a pointer to an XtCallbackRec* value.
         * Copy the pointer itself, not the pointer variable. */
        arg_return->value = (XtArgVal)(*(XtCallbackList *)to_val.addr);
    } else {
        if (to_val.size == sizeof(long))
            arg_return->value = (XtArgVal)*(long*)to_val.addr;
        else if (to_val.size == sizeof(int))
            arg_return->value = (XtArgVal)*(int*)to_val.addr;
        else if (to_val.size == sizeof(short))
            arg_return->value = (XtArgVal)*(short*)to_val.addr;
        else if (to_val.size == sizeof(char))
            arg_return->value = (XtArgVal)*(char*)to_val.addr;
        else if (to_val.size == sizeof(XtArgVal))
            arg_return->value = *(XtArgVal*)to_val.addr;
        else if (to_val.size > sizeof(XtArgVal)) {
            arg_return->value = (XtArgVal)XtMalloc(to_val.size);
            memory_return->value = (XtArgVal)memcpy((void*)arg_return->value, to_val.addr, to_val.size);
        }
    }
    return 1;
}

void TypedArgListToArgListWithClass(Widget parent, WidgetClass child_class, XtTypedArgList typed_arg_list, int max_count,
                            ArgList *args_return, Cardinal *num_args_return) {
    int count;
    ArgList args = (ArgList)NULL;
    XtResourceList resources = (XtResourceList)NULL;
    Cardinal num_resources = 0;
    if ((max_count == 0) || (parent == NULL)) {
        *num_args_return = 0;
        *args_return = (ArgList)NULL;
        return;
    }
    GetAllResourcesForChild(parent, child_class, &resources, &num_resources);
    args = (ArgList)XtMalloc((unsigned)(max_count * 2 * sizeof(Arg)));
    for (count = max_count * 2; --count >= 0;) args[count].value = (XtArgVal)NULL;
    Cardinal success_count = 0;
    for (int i = 0; i < max_count; i++) {
        if (TypedArgToArg(parent, &typed_arg_list[i], &args[success_count], resources, num_resources, &args[max_count + success_count])) {
            success_count++;
        }
    }
    XtFree((XtPointer)resources);
    *num_args_return = success_count;
    *args_return = (ArgList)args;
}

int xtcreate_lua(lua_State *L) {
    int num_args = lua_gettop(L);
    if (num_args < 3) return 0;
    for (int i = 1; i <= num_args; i++) {
        /* The parent (argument 3) may be a Widget light userdata. */
        if (i == 3 && lua_isuserdata(L, i))
            continue;
        const char *s = luastring(L, i);
        if (s == NULL) {
            fprintf(stderr, "argument %d must be a string\n", i);
            goto fail;
        }
    }
    const char *name = luastring(L, 1);
    const char *class_name = luastring(L, 2);
    Widget parent = luaarg_to_widget(L, 3);
    if (parent == NULL) {
        fprintf(stderr, "xtcreate: parent not found for '%s'\n", name);
        goto fail;
    }
    XtAppContext app = XtWidgetToApplicationContext(parent);
    WidgetClass class = lui_find_class(app, class_name);
    if (class == NULL) {
        fprintf(stderr, "xtcreate: class '%s' not found\n", class_name);
        goto fail;
    }
    int pairs = (num_args - 3) / 2;
    int arg_list = (pairs > 0) ? m_create(pairs, sizeof(XtTypedArg)) : 0;
    int i = 4;
    int p_count = pairs;
    while (p_count-- > 0) {
        XtTypedArg *arg = m_add(arg_list);
        arg->name = (char*)luastring(L, i++);
        const char *s = luastring(L, i++);
        arg->type = XtRString;
        arg->value = (XtArgVal)s;
        arg->size = strlen(s) + 1;
    }
    Widget w;
    ArgList args = NULL;
    Cardinal num_converted = 0;
    int input_count = arg_list ? m_len(arg_list) : 0;
    if (input_count > 0) {
        ArgList conv_args;
        Cardinal conv_num;
        TypedArgListToArgListWithClass(parent, class, m_buf(arg_list), input_count, &conv_args, &conv_num);
        if (conv_num > 0) {
            args = conv_args;
            num_converted = conv_num;
        } else if (conv_args) {
            XtFree((char*)conv_args);
        }
    }
    w = XtCreateWidget((char*)name, class, parent, args, num_converted);
    if (args) {
        /* Converted strings/structs live in the second half of the array,
         * starting at the original argument count. */
        for (Cardinal i = 0; i < num_converted; i++) {
            Arg *mem = &args[input_count + i];
            if (mem->value != 0)
                XtFree((char*)mem->value);
        }
        XtFree((char*)args);
    }
    if (w == NULL) {
        if (arg_list) m_free(arg_list);
        goto fail;
    }
    if (arg_list) m_free(arg_list);
    register_widget(name, w);
    lui_register_widget(name, w);
    XtManageChild(w);
    lua_pushlightuserdata(L, w);
    return 1;
fail:
    lua_pushnil(L);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Multi-window support: one top-level shell per app.                  */
/* ------------------------------------------------------------------ */

static void app_shell_close_cb(Widget w, XtPointer client, XEvent *ev,
                               Boolean *cont)
{
    (void)client;
    if (!ev || ev->type != ClientMessage) return;
    if (ev->xclient.message_type !=
        XInternAtom(XtDisplay(w), "WM_PROTOCOLS", False)) return;
    if ((Atom)ev->xclient.data.l[0] !=
        XInternAtom(XtDisplay(w), "WM_DELETE_WINDOW", False)) return;

    if (cont) *cont = False;
    if (L_GLOBAL) {
        lua_getglobal(L_GLOBAL, "xtcw_shell_close_requested");
        if (lua_isfunction(L_GLOBAL, -1)) {
            lua_pushstring(L_GLOBAL, XtName(w));
            if (lua_pcall(L_GLOBAL, 1, 0, 0) != LUA_OK) {
                fprintf(stderr, "xtcw_shell_close_requested error: %s\n",
                        lua_tostring(L_GLOBAL, -1));
                lua_pop(L_GLOBAL, 1);
            }
            return;
        }
        lua_pop(L_GLOBAL, 1);
    }
    XtDestroyWidget(w);
}

int xtcw_shell_create_lua(lua_State *L)
{
    const char *name = luaL_checkstring(L, 1);
    const char *title = luaL_optstring(L, 2, name);
    int width = (int)luaL_optinteger(L, 3, 640);
    int height = (int)luaL_optinteger(L, 4, 480);
    Arg args[2];

    if (!TopLevel) {
        lua_pushnil(L);
        return 1;
    }

    XtSetArg(args[0], XtNwidth, width);
    XtSetArg(args[1], XtNheight, height);
    Widget shell = XtAppCreateShell((char*)name, "XtcwApp",
                                    topLevelShellWidgetClass,
                                    XtDisplay(TopLevel), args, 2);
    if (!shell) {
        lua_pushnil(L);
        return 1;
    }

    XtVaSetValues(shell,
                  XtNtitle, title,
                  XtNallowShellResize, True,
                  XtNinput, True,
                  XtNmappedWhenManaged, False,
                  NULL);

    register_widget(name, shell);
    lui_register_widget(name, shell);
    lua_pushlightuserdata(L, shell);
    return 1;
}

int xtcw_shell_show_lua(lua_State *L)
{
    Widget w = luaarg_to_widget(L, 1);
    if (!w) return 0;

    XtRealizeWidget(w);
    Atom wm_delete = XInternAtom(XtDisplay(w), "WM_DELETE_WINDOW", False);
    XSetWMProtocols(XtDisplay(w), XtWindow(w), &wm_delete, 1);
    XtAddEventHandler(w, NoEventMask, True,
                      (XtEventHandler)app_shell_close_cb, NULL);
    XtMapWidget(w);
    return 0;
}

int xtcw_shell_destroy_lua(lua_State *L)
{
    Widget w = luaarg_to_widget(L, 1);
    if (w) XtDestroyWidget(w);
    return 0;
}

int xtcw_shell_set_title_lua(lua_State *L)
{
    Widget w = luaarg_to_widget(L, 1);
    const char *title = luaL_checkstring(L, 2);
    if (w) XtVaSetValues(w, XtNtitle, title, NULL);
    return 0;
}

int xtcw_shell_raise_lua(lua_State *L)
{
    Widget w = luaarg_to_widget(L, 1);
    if (w && XtIsRealized(w)) {
        XRaiseWindow(XtDisplay(w), XtWindow(w));
        XSetInputFocus(XtDisplay(w), XtWindow(w), RevertToParent, CurrentTime);
    }
    return 0;
}

int xtcw_shell_fit_lua(lua_State *L)
{
    Widget shell = luaarg_to_widget(L, 1);
    Widget root = luaarg_to_widget(L, 2);
    if (shell && root) {
        Dimension width = 0, height = 0;
        XtVaGetValues(root, XtNwidth, &width, XtNheight, &height, NULL);
        if (width > 0 && height > 0) {
            XtVaSetValues(shell, XtNwidth, width, XtNheight, height, NULL);
        }
    }

    return 0;
}

int xtcw_shell_set_geometry_lua(lua_State *L)
{
    Widget shell = luaarg_to_widget(L, 1);
    if (!shell) return 0;

    int x = (int)luaL_optinteger(L, 2, 0);
    int y = (int)luaL_optinteger(L, 3, 0);
    int width = (int)luaL_optinteger(L, 4, 0);
    int height = (int)luaL_optinteger(L, 5, 0);

    if (width > 0 && height > 0)
        XtVaSetValues(shell, XtNwidth, width, XtNheight, height, NULL);
    XtVaSetValues(shell, XtNx, x, XtNy, y, NULL);

    if (XtIsRealized(shell)) {
        XMoveResizeWindow(XtDisplay(shell), XtWindow(shell),
                          x, y,
                          width > 0 ? width : 1,
                          height > 0 ? height : 1);
        XFlush(XtDisplay(shell));
    }
    return 0;
}

int xtsetvalue_lua(lua_State *L) {
    Widget w = luaarg_to_widget(L, 1);
    if (!w) return 0;
    int nargs = lua_gettop(L);
    int pairs = (nargs - 1) / 2;
    if (pairs < 1) return 0;
    int targ_list = m_create(pairs, sizeof(XtTypedArg));
    int argi = 2;
    while (argi <= nargs) {
        int cnt = luaarg_to_args(targ_list, L, argi, nargs);
        if (cnt == 0) {
            fprintf(stderr, "cannot parse argument %d\n", argi);
            lua_pushnil(L);
            goto cleanup;
        }
        argi += cnt;
    }
    ArgList args;
    Cardinal max_args;
    int input_count = m_len(targ_list);
    Widget parent = XtParent(w);
    TypedArgListToArgListWithClass(parent, XtClass(w), m_buf(targ_list), input_count, &args, &max_args);
    XtSetValues(w, args, max_args);
    if (args) {
        for (Cardinal i = 0; i < max_args; i++) {
            Arg *mem = &args[input_count + i];
            if (mem->value != 0)
                XtFree((char*)mem->value);
        }
        XtFree((char*)args);
    }
cleanup:
    m_free(targ_list);
    return 0;
}

int xtgetvalue_lua(lua_State *L) {
    Widget w = luaarg_to_widget(L, 1);
    const char *res = luastring(L, 2);
    if (!w || !res) return 0;
    String res_type = lui_get_resource_type(w, res);
    if (res_type == NULL) {
        lua_pushnil(L);
        return 1;
    }
    if (strcmp(res_type, XtRInt) == 0 ||
        strcmp(res_type, XtRShort) == 0 ||
        strcmp(res_type, XtRDimension) == 0 ||
        strcmp(res_type, XtRPosition) == 0 || strcmp(res_type, XtRCardinal) == 0) {
        int val;
        XtVaGetValues(w, res, &val, NULL);
        lua_pushinteger(L, val);
    } else if (strcmp(res_type, XtRBoolean) == 0) {
        Boolean val;
        XtVaGetValues(w, res, &val, NULL);
        lua_pushboolean(L, val);
    } else {
        char *val = NULL;
        XtVaGetValues(w, res, &val, NULL);
        if (val) lua_pushstring(L, val);
        else lua_pushnil(L);
    }
    /* lui_get_resource_type returns an XtNewString copy. */
    XtFree(res_type);
    return 1;
}

/* Return a KaroEd's full buffer as a Lua string. KaroEd has no `text`
 * resource, so forms need this explicit getter to round-trip editor content. */
int xtkaroed_get_text_lua(lua_State *L) {
    Widget w = luaarg_to_widget(L, 1);
    char *text = w ? karoEd_get_text(w) : NULL;
    lua_pushstring(L, text ? text : "");
    if (text) XtFree(text);
    return 1;
}

int xtaction_lua(lua_State *L) {
    Widget w = NULL;
    int nargs = lua_gettop(L);
    int str = m_create(10, sizeof(char*));
    if (nargs < 2 || !(w = luaarg_to_widget(L, 1))) {
        m_free(str);
        xt_error_set(XT_ERR_ARG, "xtaction(widget, action, args...)");
        lua_pushinteger(L, xt_errno);
        lua_pushstring(L, xt_errmsg);
        return 2;
    }
    const char *action = luastring(L, 2);
    int i = 3;
    while ((i = app_arg_lua(L, i, nargs, str)));

    /* errno-style: the action procs are void, so they report through the
     * shared error state.  Clear it first so a previous error cannot leak
     * into this call. */
    xt_error_clear();
    XtCallActionProc(w, action, NULL, m_buf(str), m_len(str));
    m_free(str);

    lua_pushinteger(L, xt_errno);
    lua_pushstring(L, xt_errmsg);
    return 2;
}

int xtmanage_lua(lua_State *L) {
    Widget w = luaarg_to_widget(L, 1);
    if (w) XtManageChild(w);
    return 0;
}

int xtunmanage_lua(lua_State *L) {
    Widget w = luaarg_to_widget(L, 1);
    if (w) XtUnmanageChild(w);
    return 0;
}

int xtdestroy_lua(lua_State *L) {
    Widget w = luaarg_to_widget(L, 1);
    if (w) XtDestroyWidget(w);
    return 0;
}

int mls_create_lua(lua_State *L) {
    int size = luaL_checkinteger(L, 1);
    int width = luaL_checkinteger(L, 2);
    lua_pushinteger(L, m_create(size, width));
    return 1;
}

int mls_put_string_lua(lua_State *L) {
    int handle = luaL_checkinteger(L, 1);
    const char *s = luaL_checkstring(L, 2);
    char *dup = strdup(s);
    m_put(handle, &dup);
    return 0;
}

int mls_clear_lua(lua_State *L) {
    int handle = luaL_checkinteger(L, 1);
    m_clear(handle);
    return 0;
}

int mls_len_lua(lua_State *L) {
    int handle = luaL_checkinteger(L, 1);
    lua_pushinteger(L, m_len(handle));
    return 1;
}

int mls_get_string_lua(lua_State *L) {
    int handle = luaL_checkinteger(L, 1);
    int index = luaL_checkinteger(L, 2);
    if (index < 0 || index >= m_len(handle)) return 0;
    char **s = (char **)mls(handle, index);
    if (s && *s) lua_pushstring(L, *s);
    else lua_pushnil(L);
    return 1;
}

static void timeout_callback(XtPointer client_data, XtIntervalId *id) {
    typedef struct { lua_State *L; int ref; } timeout_data_t;
    timeout_data_t *td = (timeout_data_t *)client_data;
    lua_State *L = td->L;
    int ref = td->ref;
    free(td);
    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
        fprintf(stderr, "xtapptimeout callback error: %s\n", lua_tostring(L, -1));
        lua_pop(L, 1);
    }
    luaL_unref(L, LUA_REGISTRYINDEX, ref);
}

int xtapptimeout_lua(lua_State *L) {
    extern XtAppContext LUAXT_APP;
    int ms = luaL_checkinteger(L, 1);
    if (lua_type(L, 2) != LUA_TFUNCTION) {
        fprintf(stderr, "xtapptimeout: second arg must be function\n");
        lua_pushnil(L);
        return 1;
    }
    lua_pushvalue(L, 2);
    int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    typedef struct { lua_State *L; int ref; } timeout_data_t;
    timeout_data_t *td = malloc(sizeof(timeout_data_t));
    td->L = L;
    td->ref = ref;
    XtAppAddTimeOut(LUAXT_APP, ms, (XtTimerCallbackProc)timeout_callback, (XtPointer)td);
    lua_pushinteger(L, ref);
    return 1;
}

int xtgeometry_lua(lua_State *L) {
    Widget w = luaarg_to_widget(L, 1);
    if (!w) {
        lua_pushnil(L);
        return 1;
    }
    Position x = 0, y = 0;
    Dimension width = 0, height = 0;
    XtVaGetValues(w,
        XtNx, &x,
        XtNy, &y,
        XtNwidth, &width,
        XtNheight, &height,
        NULL);
    lua_createtable(L, 0, 4);
    lua_pushstring(L, "x");
    lua_pushinteger(L, (lua_Integer)x);
    lua_rawset(L, -3);
    lua_pushstring(L, "y");
    lua_pushinteger(L, (lua_Integer)y);
    lua_rawset(L, -3);
    lua_pushstring(L, "width");
    lua_pushinteger(L, (lua_Integer)width);
    lua_rawset(L, -3);
    lua_pushstring(L, "height");
    lua_pushinteger(L, (lua_Integer)height);
    lua_rawset(L, -3);
    return 1;
}

static int x11_error_count = 0;

static int x11_error_handler(Display *display, XErrorEvent *event) {
    x11_error_count++;
    char buf[256];
    XGetErrorText(display, event->error_code, buf, sizeof(buf));
    fprintf(stderr, "X11 Error: %s (request=%d, minor=%d, resource=%lu)\n",
        buf, event->request_code, event->minor_code, (unsigned long)event->resourceid);
    return 0;
}

int xterror_count_lua(lua_State *L) {
    int nargs = lua_gettop(L);
    if (nargs >= 1 && lua_isboolean(L, 1) && lua_toboolean(L, 1)) {
        x11_error_count = 0;
        XSetErrorHandler(x11_error_handler);
    }
    lua_pushinteger(L, (lua_Integer)x11_error_count);
    return 1;
}
