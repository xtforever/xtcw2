/* widget_stub.c - minimal Xt harness for testing a single XTCW widget.
 *
 * Creates a top-level ApplicationShell and one managed widget.  The widget
 * class is selected by name through the XTCW class registry, so the same
 * binary can be used for any registered widget:
 *
 *   tools/widget_stub -class EqFader -width 600 -height 600 \
 *       -label "1 kHz" -quit-after 1500
 *
 * Options before the regular Xt options:
 *   -class NAME       registered widget class (default: EqFader)
 *   -name NAME        instance name (default: widget)
 *   -width N          widget width in pixels (default: 600)
 *   -height N         widget height in pixels (default: 600)
 *   -label TEXT       optional XtNlabel value
 *   -value N          optional XtNvalue value (integer)
 *   -change-value N   value set via XtVaSetValues after realize
 *   -change-after MS  delay for -change-value (default: 500)
 *   -quit-after MS    exit after MS milliseconds (0 = run until closed)
 *   -h, --help        show this help
 *
 * Any remaining arguments are passed to XtOpenApplication(), e.g.
 * -display :99 or -xrm '*font: Sans-10'.
 *
 * Build: tools/build_widget_stub.sh
 *
 * xtrace example (from the repo root):
 *   xvfb-run -a bash -c 'xtrace -c -D :8 -d "$DISPLAY" -o /tmp/stub.trace -- \
 *       ./tools/widget_stub -class EqFader -width 600 -height 600 \
 *       -label "1 kHz" -change-value 600 -quit-after 1500'
 *   python3 tools/xtrace_stats.py --json /tmp/stub.trace
 */

#include <X11/Intrinsic.h>
#include <X11/Shell.h>
#include <X11/StringDefs.h>

#include <xtcw/register_wb.h>
#include "wcl_compat.h"
#include "mls.h"
#include "conststr.h"
#include "theme.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(const char *prog)
{
    fprintf(stderr,
        "usage: %s [-class NAME] [-name NAME] [-width N] [-height N]\n"
        "          [-label TEXT] [-value N] [-quit-after MS] [Xt options]\n"
        "\n"
        "  -class NAME       registered widget class (default: EqFader)\n"
        "  -name NAME        widget instance name (default: widget)\n"
        "  -width N          widget width in pixels (default: 600)\n"
        "  -height N         widget height in pixels (default: 600)\n"
        "  -label TEXT       optional XtNlabel value\n"
        "  -value N          optional integer XtNvalue\n"
        "  -change-value N   value set via XtVaSetValues after realize\n"
        "  -change-after MS  delay for -change-value (default: 500)\n"
        "  -quit-after MS    exit after MS milliseconds (0 = until closed)\n"
        "  -h, --help        show this help\n",
        prog);
}

static int parse_int(const char *s, int *out)
{
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (!s || !*s || (end && *end != '\0')) return 0;
    *out = (int)v;
    return 1;
}

static void quit_cb(XtPointer client, XtIntervalId *id)
{
    (void)id;
    XtAppSetExitFlag((XtAppContext)client);
}

typedef struct {
    Widget widget;
    int value;
} ChangeData;

static void change_cb(XtPointer client, XtIntervalId *id)
{
    (void)id;
    ChangeData *d = (ChangeData *)client;
    XtVaSetValues(d->widget, XtNvalue, d->value, NULL);
    free(d);
}

int main(int argc, char **argv)
{
    const char *class_name = "EqFader";
    const char *instance = "widget";
    const char *label = NULL;
    int width = 600;
    int height = 600;
    int value = 0;
    int have_value = 0;
    int change_value = 0;
    int have_change_value = 0;
    int change_after = 500;
    int quit_ms = 0;

    /* Strip our own options before handing argv to Xt. */
    char **xargv = (char **)calloc((size_t)argc + 1, sizeof(char *));
    if (!xargv) {
        perror("calloc");
        return 1;
    }
    int xargc = 0;
    xargv[xargc++] = argv[0];

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            usage(argv[0]);
            free(xargv);
            return 0;
        } else if (!strcmp(argv[i], "-class") && i + 1 < argc) {
            class_name = argv[++i];
        } else if (!strcmp(argv[i], "-name") && i + 1 < argc) {
            instance = argv[++i];
        } else if (!strcmp(argv[i], "-width") && i + 1 < argc) {
            if (!parse_int(argv[++i], &width)) {
                fprintf(stderr, "%s: invalid -width\n", argv[0]);
                free(xargv);
                return 2;
            }
        } else if (!strcmp(argv[i], "-height") && i + 1 < argc) {
            if (!parse_int(argv[++i], &height)) {
                fprintf(stderr, "%s: invalid -height\n", argv[0]);
                free(xargv);
                return 2;
            }
        } else if (!strcmp(argv[i], "-label") && i + 1 < argc) {
            label = argv[++i];
        } else if (!strcmp(argv[i], "-value") && i + 1 < argc) {
            if (!parse_int(argv[++i], &value)) {
                fprintf(stderr, "%s: invalid -value\n", argv[0]);
                free(xargv);
                return 2;
            }
            have_value = 1;
        } else if (!strcmp(argv[i], "-change-value") && i + 1 < argc) {
            if (!parse_int(argv[++i], &change_value)) {
                fprintf(stderr, "%s: invalid -change-value\n", argv[0]);
                free(xargv);
                return 2;
            }
            have_change_value = 1;
        } else if (!strcmp(argv[i], "-change-after") && i + 1 < argc) {
            if (!parse_int(argv[++i], &change_after)) {
                fprintf(stderr, "%s: invalid -change-after\n", argv[0]);
                free(xargv);
                return 2;
            }
        } else if (!strcmp(argv[i], "-quit-after") && i + 1 < argc) {
            if (!parse_int(argv[++i], &quit_ms)) {
                fprintf(stderr, "%s: invalid -quit-after\n", argv[0]);
                free(xargv);
                return 2;
            }
        } else {
            xargv[xargc++] = argv[i];
        }
    }
    xargv[xargc] = NULL;

    m_init();
    conststr_init();

    XtAppContext app;
    Arg shell_args[1];
    XtSetArg(shell_args[0], XtNtitle, class_name);
    Widget top = XtOpenApplication(&app, "WidgetStub", NULL, 0,
                                   &xargc, xargv,
                                   NULL, applicationShellWidgetClass,
                                   shell_args, XtNumber(shell_args));
    if (!top) {
        fprintf(stderr, "%s: XtOpenApplication failed\n", argv[0]);
        free(xargv);
        return 1;
    }

    XtcwRegister(app);

    WidgetClass klass = lui_find_class(app, class_name);
    if (!klass) {
        fprintf(stderr, "%s: unknown widget class '%s' "
                        "(not registered by XtcwRegister)\n",
                argv[0], class_name);
        XtDestroyWidget(top);
        XtDestroyApplicationContext(app);
        conststr_free();
        m_destruct();
        free(xargv);
        return 1;
    }

    Widget w = XtVaCreateManagedWidget(instance, klass, top,
                                       XtNwidth, width,
                                       XtNheight, height,
                                       NULL);
    if (label)
        XtVaSetValues(w, XtNlabel, label, NULL);
    if (have_value)
        XtVaSetValues(w, XtNvalue, value, NULL);

    XtRealizeWidget(top);
    XSync(XtDisplay(top), False);

    if (have_change_value) {
        ChangeData *d = (ChangeData *)malloc(sizeof(*d));
        if (d) {
            d->widget = w;
            d->value = change_value;
            XtAppAddTimeOut(app, (unsigned long)change_after, change_cb, d);
        }
    }

    if (quit_ms > 0)
        XtAppAddTimeOut(app, (unsigned long)quit_ms, quit_cb, app);

    XtAppMainLoop(app);

    XtDestroyWidget(top);
    XtDestroyApplicationContext(app);
    theme_destroy();
    conststr_free();
    m_destruct();
    free(xargv);
    return 0;
}
