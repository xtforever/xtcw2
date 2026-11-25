/* Minimal LUI/Wcl compatibility layer.  See wcl_compat.h. */
#include "wcl_compat.h"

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
/* ------------------------------------------------------------------ */

typedef struct {
    char *name;
    WidgetClass klass;
} ClassEntry;

typedef struct {
    char *name;
    XtCallbackProc cb;
    XtPointer closure;
} CallbackEntry;

typedef struct {
    char *name;
    Widget widget;
} WidgetEntry;

static ClassEntry *classes;
static int nclasses, classes_cap;

static CallbackEntry *callbacks;
static int ncallbacks, callbacks_cap;

static WidgetEntry *widgets;
static int nwidgets, widgets_cap;

static Widget root_widget;

Boolean lui_cvt_string_to_callback(Display *dpy, XrmValue *args,
                                   Cardinal *num_args, XrmValue *from,
                                   XrmValue *to, XtPointer *data);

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

void lui_register_class(XtAppContext app, const char *name, WidgetClass klass)
{
    int i;
    (void)app;
    if (!name || !*name || !klass) return;
    for (i = 0; i < nclasses; i++) {
        if (strcasecmp(classes[i].name, name) == 0) {
            classes[i].klass = klass;
            return;
        }
    }
    if (nclasses == classes_cap) {
        int cap = classes_cap ? classes_cap * 2 : 32;
        ClassEntry *p = (ClassEntry *)realloc(classes, (size_t)cap * sizeof(*p));
        if (!p) return;
        classes = p;
        classes_cap = cap;
    }
    classes[nclasses].name = dup_string(name);
    classes[nclasses].klass = klass;
    nclasses++;
}

WidgetClass lui_find_class(XtAppContext app, const char *name)
{
    int i;
    (void)app;
    if (!name) return NULL;
    for (i = 0; i < nclasses; i++) {
        if (strcasecmp(classes[i].name, name) == 0)
            return classes[i].klass;
    }
    return NULL;
}

void lui_register_callback(XtAppContext app, const char *name,
                           XtCallbackProc cb, XtPointer closure)
{
    int i;
    (void)app;
    if (!name || !*name || !cb) return;
    for (i = 0; i < ncallbacks; i++) {
        if (strcasecmp(callbacks[i].name, name) == 0) {
            callbacks[i].cb = cb;
            callbacks[i].closure = closure;
            return;
        }
    }
    if (ncallbacks == callbacks_cap) {
        int cap = callbacks_cap ? callbacks_cap * 2 : 32;
        CallbackEntry *p = (CallbackEntry *)realloc(callbacks,
                                                    (size_t)cap * sizeof(*p));
        if (!p) return;
        callbacks = p;
        callbacks_cap = cap;
    }
    callbacks[ncallbacks].name = dup_string(name);
    callbacks[ncallbacks].cb = cb;
    callbacks[ncallbacks].closure = closure;
    ncallbacks++;
}

static CallbackEntry *find_callback(const char *name)
{
    int i;
    if (!name) return NULL;
    for (i = 0; i < ncallbacks; i++) {
        if (strcasecmp(callbacks[i].name, name) == 0)
            return &callbacks[i];
    }
    return NULL;
}

void lui_register_action(XtAppContext app, const char *name, XtActionProc proc)
{
    XtActionsRec rec;
    if (!app || !name || !*name || !proc) return;
    rec.string = dup_string(name);
    rec.proc = proc;
    XtAppAddActions(app, &rec, 1);
}

void lui_register_widget(const char *name, Widget w)
{
    int i;
    if (!name || !*name || !w) return;
    for (i = 0; i < nwidgets; i++) {
        if (strcmp(widgets[i].name, name) == 0) {
            widgets[i].widget = w;
            return;
        }
    }
    if (nwidgets == widgets_cap) {
        int cap = widgets_cap ? widgets_cap * 2 : 32;
        WidgetEntry *p = (WidgetEntry *)realloc(widgets,
                                                (size_t)cap * sizeof(*p));
        if (!p) return;
        widgets = p;
        widgets_cap = cap;
    }
    widgets[nwidgets].name = dup_string(name);
    widgets[nwidgets].widget = w;
    nwidgets++;
}

Widget lui_widget_by_name(const char *name)
{
    char buf[256];
    int i;
    const char *p;
    size_t n;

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

    for (i = 0; i < nwidgets; i++) {
        if (strcmp(widgets[i].name, buf) == 0)
            return widgets[i].widget;
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Callback string -> XtCallbackRec list                               */
/* ------------------------------------------------------------------ */

static void add_callback_rec(XtCallbackRec **list, int *count, int *cap,
                             XtCallbackProc cb, XtPointer closure)
{
    if (*count + 1 >= *cap) {
        int ncap = *cap ? *cap * 2 : 4;
        XtCallbackRec *p = (XtCallbackRec *)realloc(*list,
                                                    (size_t)ncap * sizeof(*p));
        if (!p) return;
        *list = p;
        *cap = ncap;
    }
    (*list)[*count].callback = cb;
    (*list)[*count].closure = closure;
    (*count)++;
}

static XtCallbackRec *build_callback_list(const char *text)
{
    char *buf, *p;
    XtCallbackRec *list = NULL;
    int count = 0, cap = 0;

    if (!text || !*text) return NULL;
    buf = dup_string(text);
    if (!buf) return NULL;

    p = buf;
    while (1) {
        char *name_start, *name_end, *arg_start = NULL, *arg_end = NULL;
        char namebuf[256];
        size_t name_len;
        CallbackEntry *entry;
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

        entry = find_callback(namebuf);

        if (entry) {
            if (arg_start && arg_end > arg_start) {
                size_t n = (size_t)(arg_end - arg_start);
                char *arg = (char *)malloc(n + 1);
                if (arg) {
                    memcpy(arg, arg_start, n);
                    arg[n] = 0;
                    closure = arg;
                }
            } else {
                closure = entry->closure;
            }
            add_callback_rec(&list, &count, &cap, entry->cb, closure);
        } else {
            fprintf(stderr, "wcl_compat: unknown callback '%s'\n", namebuf);
        }

        p = (char *)skip_ws(p);
        if (*p == ',') p++;
        if (!*p) break;
    }

    free(buf);
    if (count == 0) {
        free(list);
        return NULL;
    }
    add_callback_rec(&list, &count, &cap, NULL, NULL);
    return list;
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
