#ifndef XTCW_WIDGET_TRACE_H
#define XTCW_WIDGET_TRACE_H

/*
 * Debug-only widget method tracing.
 *
 * Add WTRACE_METHOD($) as the first statement of a widget method:
 *
 *     @proc expose
 *     {
 *         WTRACE_METHOD($);
 *         ...
 *     }
 *
 * In a MLS_DEBUG build the macro logs an ENTER line with a wall-clock
 * timestamp and a LEAVE line with the elapsed time when the method returns.
 * It is a no-op unless trace_level is greater than 100, and compiles away
 * completely in non-MLS_DEBUG builds.
 *
 * The log file defaults to /tmp/xtcw_widget_trace.log.  Override it with
 * the XTCW_WIDGET_TRACE_LOG environment variable.
 *
 * Repeated ENTER lines reveal loops / excessive expose requests; the
 * elapsed time on LEAVE identifies methods that take too long.
 */

#ifdef MLS_DEBUG

#include <X11/IntrinsicP.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

extern int trace_level;

typedef struct XtcwWidgetTraceScope {
    Widget widget;
    const char *method;
    struct timespec start;
    int active;
} XtcwWidgetTraceScope;

static inline const char *xtcw_widget_trace_path(void)
{
    const char *path = getenv("XTCW_WIDGET_TRACE_LOG");
    if (path && *path)
        return path;
    return "/tmp/xtcw_widget_trace.log";
}

static inline void xtcw_widget_trace_line(const char *event, Widget widget,
                                           const char *method,
                                           double elapsed_ms,
                                           int have_elapsed)
{
    struct timespec now;
    struct tm local;
    char stamp[32];
    const char *class_name = "?";
    const char *name = "?";
    FILE *fp;

    if (widget) {
        WidgetClass wc = XtClass(widget);
        if (wc && wc->core_class.class_name)
            class_name = wc->core_class.class_name;
        if (XtName(widget))
            name = XtName(widget);
    }

    clock_gettime(CLOCK_REALTIME, &now);
    localtime_r(&now.tv_sec, &local);
    strftime(stamp, sizeof(stamp), "%H:%M:%S", &local);

    fp = fopen(xtcw_widget_trace_path(), "a");
    if (!fp)
        return;

    if (have_elapsed) {
        fprintf(fp, "%s.%03ld %-5s %-24s widget=%s name=%s ptr=%p elapsed=%.3f ms\n",
                stamp, now.tv_nsec / 1000000L, event, method,
                class_name, name, (void *)widget, elapsed_ms);
    } else {
        fprintf(fp, "%s.%03ld %-5s %-24s widget=%s name=%s ptr=%p\n",
                stamp, now.tv_nsec / 1000000L, event, method,
                class_name, name, (void *)widget);
    }

    fclose(fp);
}

static inline XtcwWidgetTraceScope
xtcw_widget_trace_begin(Widget widget, const char *method)
{
    XtcwWidgetTraceScope scope;

    scope.widget = widget;
    scope.method = method;
    scope.start.tv_sec = 0;
    scope.start.tv_nsec = 0;
    scope.active = (trace_level > 100);

    if (scope.active) {
        xtcw_widget_trace_line("ENTER", widget, method, 0.0, 0);
        clock_gettime(CLOCK_MONOTONIC, &scope.start);
    }

    return scope;
}

static inline void xtcw_widget_trace_end(XtcwWidgetTraceScope *scope)
{
    struct timespec now;
    double elapsed_ms;

    if (!scope || !scope->active)
        return;

    clock_gettime(CLOCK_MONOTONIC, &now);
    elapsed_ms = (double)(now.tv_sec - scope->start.tv_sec) * 1000.0
               + (double)(now.tv_nsec - scope->start.tv_nsec) / 1000000.0;

    xtcw_widget_trace_line("LEAVE", scope->widget, scope->method,
                           elapsed_ms, 1);
    scope->active = 0;
}

#define XTCW_WTRACE_CONCAT_(a, b) a##b
#define XTCW_WTRACE_CONCAT(a, b) XTCW_WTRACE_CONCAT_(a, b)

#define WTRACE_METHOD(widget)                                              \
    XtcwWidgetTraceScope XTCW_WTRACE_CONCAT(xtcw_widget_trace_scope_,     \
                                            __LINE__)                      \
        __attribute__((cleanup(xtcw_widget_trace_end), unused)) =          \
        xtcw_widget_trace_begin((Widget)(widget), __FUNCTION__)

#else /* MLS_DEBUG */

#define WTRACE_METHOD(widget) ((void)0)

#endif /* MLS_DEBUG */

#endif /* XTCW_WIDGET_TRACE_H */
