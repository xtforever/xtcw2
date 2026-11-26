/* Minimal LUI/Wcl compatibility layer.  See wcl_compat.h. */
#include "wcl_compat.h"

#include "m_tool.h"
#include "mls.h"

#include <X11/Shell.h>
#include <X11/Intrinsic.h>
#include <X11/StringDefs.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ------------------------------------------------------------------ */
/* Registries                                                          */
/*                                                                    */
/* Every name is interned through conststr and stored as an int handle. */
/* The registries are MLS arrays sorted by that handle, so lookup is   */
/* m_bsearch() and registration is m_binsert().                        */
/* ------------------------------------------------------------------ */

typedef struct {
    int name;                   /* conststr handle */
    WidgetClass klass;
} ClassEntry;

typedef struct {
    int name;                   /* conststr handle */
    XtCallbackProc cb;
    XtPointer closure;
} CallbackEntry;

typedef struct {
    int name;                   /* conststr handle */
    Widget widget;
} WidgetEntry;

static int classes;             /* MLS array of ClassEntry */
static int callbacks;           /* MLS array of CallbackEntry */
static int widgets;             /* MLS array of WidgetEntry */
static int callback_lists;      /* MLS array of callback-list handles */

static Widget root_widget;

Boolean lui_cvt_string_to_callback(Display *dpy, XrmValue *args,
                                   Cardinal *num_args, XrmValue *from,
                                   XrmValue *to, XtPointer *data);

/* All entry structs start with their conststr handle, so one comparator is
 * enough.  m_binsert() and m_bsearch() must use the same ordering. */
static int cmp_name(const void *a, const void *b)
{
    int ka = *(const int *)a;
    int kb = *(const int *)b;
    return (ka > kb) - (ka < kb);
}

/* ci != 0: canonicalise to lower case (class and callback names used to be
 * looked up with strcasecmp).  insert != 0: intern the string, otherwise only
 * search the existing conststr table. */
static int name_handle(const char *s, int ci, int insert)
{
    int m, h;

    if (!s || !*s) return 0;
    m = s_printf(0, 0, "%s", s);
    if (!m) return 0;
    if (ci) s_lower(m);
    h = insert ? conststr_lookup_c(CHARP(m)) : conststr_find_c(CHARP(m));
    m_free(m);
    return h;
}

/* Insert a new entry or update the existing one in place. */
static void reg_upsert(int *list, const void *entry, size_t width)
{
    int p;

    if (*list == 0) *list = m_create(16, (int)width);
    p = m_binsert(*list, entry, cmp_name, 0);
    if (p < 0) {
        p = (-p) - 1;
        memcpy(mls(*list, p), entry, width);
    }
}

static int reg_find(int list, const void *key)
{
    if (list == 0) return -1;
    return m_bsearch(key, list, cmp_name);
}

static char *dup_string(const char *s)
{
    size_t n;
    char *out;
    if (!s) s = "";
    n = strlen(s) + 1;
    out = (char *)malloc(n);
    if (out) memcpy(out, s, n);
    return out;
}

static const char *skip_ws(const char *p)
{
    while (p && *p && isspace((unsigned char)*p)) p++;
    return p;
}

static void track_callback_list(int list)
{
    if (!list) return;
    if (!callback_lists)
        callback_lists = m_create(4, sizeof(int));
    m_put(callback_lists, &list);
}

static void register_intrinsic_classes(XtAppContext app)
{
    lui_register_class(app, "coreWidgetClass", coreWidgetClass);
    lui_register_class(app, "compositeWidgetClass", compositeWidgetClass);
    lui_register_class(app, "constraintWidgetClass", constraintWidgetClass);
    lui_register_class(app, "shellWidgetClass", shellWidgetClass);
    lui_register_class(app, "overrideShellWidgetClass", overrideShellWidgetClass);
    lui_register_class(app, "transientShellWidgetClass", transientShellWidgetClass);
    lui_register_class(app, "topLevelShellWidgetClass", topLevelShellWidgetClass);
    lui_register_class(app, "applicationShellWidgetClass", applicationShellWidgetClass);
    lui_register_class(app, "sessionShellWidgetClass", sessionShellWidgetClass);
    lui_register_class(app, "wmShellWidgetClass", wmShellWidgetClass);
}

void lui_wcl_init(Widget root)
{
    XtAppContext app;
    if (!root) return;
    /* conststr owns the interned names; lazy init also covers callers that
     * never called conststr_init() explicitly. */
    conststr_init();
    root_widget = root;
    app = XtWidgetToApplicationContext(root);
    register_intrinsic_classes(app);
    /* Wcl's converter needed the widget being created; ours does not. */
    XtSetTypeConverter(XtRString, XtRCallback, lui_cvt_string_to_callback,
                       NULL, 0, XtCacheNone, NULL);
    lui_register_widget(XtName(root), root);
}

Widget lui_wcl_root(void)
{
    return root_widget;
}

void lui_wcl_shutdown(void)
{
    int i;

    if (callback_lists) {
        for (i = 0; i < m_len(callback_lists); i++) {
            int list = INT(callback_lists, i);
            m_free(list);
        }
        m_free(callback_lists);
        callback_lists = 0;
    }
    if (classes) {
        m_free(classes);
        classes = 0;
    }
    if (callbacks) {
        m_free(callbacks);
        callbacks = 0;
    }
    if (widgets) {
        m_free(widgets);
        widgets = 0;
    }
    root_widget = NULL;
}

void lui_register_class(XtAppContext app, const char *name, WidgetClass klass)
{
    ClassEntry e;
    (void)app;
    if (!name || !*name || !klass) return;
    e.name = name_handle(name, 1, 1);
    if (!e.name) return;
    e.klass = klass;
    reg_upsert(&classes, &e, sizeof(e));
}

WidgetClass lui_find_class(XtAppContext app, const char *name)
{
    ClassEntry key;
    int p;
    (void)app;
    if (!name || !*name) return NULL;
    key.name = name_handle(name, 1, 0);
    if (!key.name) return NULL;
    key.klass = NULL;
    p = reg_find(classes, &key);
    return p < 0 ? NULL : ((ClassEntry *)mls(classes, p))->klass;
}

void lui_register_callback(XtAppContext app, const char *name,
                           XtCallbackProc cb, XtPointer closure)
{
    CallbackEntry e;
    (void)app;
    if (!name || !*name || !cb) return;
    e.name = name_handle(name, 1, 1);
    if (!e.name) return;
    e.cb = cb;
    e.closure = closure;
    reg_upsert(&callbacks, &e, sizeof(e));
}

static int find_callback_index(const char *name)
{
    CallbackEntry key;
    if (!name || !*name) return -1;
    key.name = name_handle(name, 1, 0);
    if (!key.name) return -1;
    key.cb = NULL;
    key.closure = NULL;
    return reg_find(callbacks, &key);
}

void lui_register_action(XtAppContext app, const char *name, XtActionProc proc)
{
    XtActionsRec rec;
    int h;
    if (!app || !name || !*name || !proc) return;
    h = conststr_lookup_c(name);
    if (!h) return;
    rec.string = CHARP(h);
    rec.proc = proc;
    XtAppAddActions(app, &rec, 1);
}

void lui_register_widget(const char *name, Widget w)
{
    WidgetEntry e;
    if (!name || !*name || !w) return;
    e.name = name_handle(name, 0, 1);
    if (!e.name) return;
    e.widget = w;
    reg_upsert(&widgets, &e, sizeof(e));
}

Widget lui_widget_by_name(const char *name)
{
    char buf[256];
    const char *p;
    size_t n;
    WidgetEntry key;
    int pos;

    if (!name) return root_widget;
    p = skip_ws(name);
    n = strlen(p);
    while (n > 0 && isspace((unsigned char)p[n - 1])) n--;
    if (n == 0 || (n == 1 && p[0] == '.')) return root_widget;
    if (n >= sizeof(buf)) n = sizeof(buf) - 1;
    memcpy(buf, p, n);
    buf[n] = 0;

    if (root_widget && strcmp(buf, XtName(root_widget)) == 0)
        return root_widget;

    key.name = name_handle(buf, 0, 0);
    if (!key.name) return NULL;
    key.widget = NULL;
    pos = reg_find(widgets, &key);
    return pos < 0 ? NULL : ((WidgetEntry *)mls(widgets, pos))->widget;
}

/* ------------------------------------------------------------------ */
/* Callback string -> XtCallbackRec list                               */
/* ------------------------------------------------------------------ */

static XtCallbackRec *build_callback_list(const char *text)
{
    char *buf, *p;
    int list;
    int count = 0;

    if (!text || !*text) return NULL;
    buf = dup_string(text);
    if (!buf) return NULL;
    list = m_create(4, sizeof(XtCallbackRec));

    p = buf;
    while (1) {
        char *name_start, *name_end, *arg_start = NULL, *arg_end = NULL;
        char namebuf[256];
        size_t name_len;
        int entry_idx;
        XtPointer closure = NULL;

        p = (char *)skip_ws(p);
        if (!*p || *p == ')') break;
        if (*p == ',') { p++; continue; }

        name_start = p;
        while (*p && !isspace((unsigned char)*p) && *p != '(' && *p != ',')
            p++;
        name_end = p;
        name_len = (size_t)(name_end - name_start);
        if (name_len >= sizeof(namebuf)) name_len = sizeof(namebuf) - 1;
        memcpy(namebuf, name_start, name_len);
        namebuf[name_len] = 0;
        p = (char *)skip_ws(p);

        if (*p == '(') {
            int depth = 0;
            p++;
            arg_start = p;
            while (*p) {
                if (*p == '(') depth++;
                else if (*p == ')') {
                    if (depth == 0) break;
                    depth--;
                }
                p++;
            }
            arg_end = p;
            if (*p == ')') p++;
        } else if (*p && *p != ',') {
            arg_start = p;
            while (*p && *p != ',') p++;
            arg_end = p;
        }

        if (arg_start && arg_end) {
            while (arg_end > arg_start && isspace((unsigned char)arg_end[-1]))
                arg_end--;
            while (arg_start < arg_end && isspace((unsigned char)*arg_start))
                arg_start++;
        }

        entry_idx = find_callback_index(namebuf);

        if (entry_idx >= 0) {
            CallbackEntry *entry =
                (CallbackEntry *)mls(callbacks, entry_idx);
            if (arg_start && arg_end > arg_start) {
                char saved = *arg_end;
                int h;
                *arg_end = 0;
                h = conststr_lookup_c(arg_start);
                *arg_end = saved;
                closure = h ? (XtPointer)CHARP(h) : NULL;
            } else {
                closure = entry->closure;
            }
            {
                XtCallbackRec rec;
                rec.callback = entry->cb;
                rec.closure = closure;
                m_put(list, &rec);
                count++;
            }
        } else {
            fprintf(stderr, "wcl_compat: unknown callback '%s'\n", namebuf);
        }

        p = (char *)skip_ws(p);
        if (*p == ',') p++;
        if (!*p) break;
    }

    free(buf);
    if (count == 0) {
        m_free(list);
        return NULL;
    }
    {
        XtCallbackRec terminator = { NULL, NULL };
        m_put(list, &terminator);
    }
    track_callback_list(list);
    return (XtCallbackRec *)m_buf(list);
}

static XtCallbackRec *last_callback_list;

Boolean lui_cvt_string_to_callback(Display *dpy, XrmValue *args,
                                   Cardinal *num_args, XrmValue *from,
                                   XrmValue *to, XtPointer *data)
{
    XtCallbackRec *list;
    (void)dpy; (void)args; (void)num_args; (void)data;

    list = build_callback_list((const char *)from->addr);
    if (to->addr) {
        if (to->size < sizeof(XtCallbackRec *)) {
            to->size = sizeof(XtCallbackRec *);
            return False;
        }
        *(XtCallbackRec **)to->addr = list;
    } else {
        last_callback_list = list;
        to->addr = (XPointer)&last_callback_list;
        to->size = sizeof(XtCallbackRec *);
    }
    return True;
}

/* ------------------------------------------------------------------ */
/* Resource type lookup                                                */
/* ------------------------------------------------------------------ */

char *lui_get_resource_type(Widget w, const char *res_name)
{
    XtResourceList res_list;
    Cardinal num, i;
    char *ret = NULL;

    if (!w || !res_name) return NULL;

    XtGetResourceList(XtClass(w), &res_list, &num);
    for (i = 0; i < num; i++) {
        if (strcasecmp(res_name, res_list[i].resource_name) == 0 ||
            strcasecmp(res_name, res_list[i].resource_class) == 0) {
            ret = XtNewString(res_list[i].resource_type);
            XtFree((char *)res_list);
            return ret;
        }
    }
    XtFree((char *)res_list);

    {
        Widget parent = XtParent(w);
        if (parent && XtIsConstraint(parent)) {
            XtGetConstraintResourceList(XtClass(parent), &res_list, &num);
            for (i = 0; i < num; i++) {
                if (strcasecmp(res_name, res_list[i].resource_name) == 0 ||
                    strcasecmp(res_name, res_list[i].resource_class) == 0) {
                    ret = XtNewString(res_list[i].resource_type);
                    XtFree((char *)res_list);
                    return ret;
                }
            }
            XtFree((char *)res_list);
        }
    }
    return NULL;
}
