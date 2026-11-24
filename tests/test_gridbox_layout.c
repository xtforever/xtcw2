#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <X11/Intrinsic.h>
#include <X11/Shell.h>
#include <X11/StringDefs.h>
#include <xtcw/Wlabel.h>
#include <xtcw/Gridbox.h>
#include "mls.h"
#include "m_tool.h"

static int x11_errors = 0;
static int x11_error_handler(Display *d, XErrorEvent *e) { (void)d; (void)e; x11_errors++; return 0; }
static int warnings = 0;
static void warning_handler(String msg) { (void)msg; warnings++; }

int main(int argc, char **argv) {
    m_init();
    conststr_init();

    XtAppContext app;
    XtSetWarningHandler(warning_handler);
    XSetErrorHandler(x11_error_handler);

    Widget shell = XtVaAppInitialize(&app, "Test", NULL, 0,
        &argc, argv, NULL,
        XtNallowShellResize, True,
        XtNmappedWhenManaged, False,
        NULL);

    Widget grid = XtVaCreateManagedWidget("grid", gridboxWidgetClass, shell,
        XtNwidth, 200, XtNheight, 200,
        NULL);

    Widget child[4];
    for (int i = 0; i < 4; i++) {
        char name[32]; snprintf(name, 32, "child%d", i);
        child[i] = XtVaCreateManagedWidget(name, wlabelWidgetClass, grid,
            XtNlabel, name,
            XtNgridx, i % 2,
            XtNgridy, i / 2,
            XtNweightx, 1, XtNweighty, 1,
            XtNfill, 3,
            NULL);
    }
    XtRealizeWidget(shell);

    /* xt_bridge passes a 128-byte scratch buffer to XtConvertAndStore.  The
     * FillType converter must report sizeof(FillType), otherwise the bridge
     * treats the value as a large struct and passes a pointer to
     * XtCreateWidget; the constraint then contains an address instead of
     * FillBoth (this made LUI grids collapse to their preferred width). */
    {
        XrmValue from, to;
        char scratch[128];
        FillType *out = (FillType *)scratch;
        from.addr = (XPointer)"both";
        from.size = sizeof("both");
        to.addr = (XPointer)scratch;
        to.size = sizeof(scratch);
        assert(XtConvertAndStore(child[0], XtRString, &from,
                                 XtRFillType, &to));
        assert(to.size == sizeof(FillType));
        assert(*out == FillBoth);
    }

    for (int i = 0; i < 4; i++) {
        Dimension w = 0, h = 0;
        XtVaGetValues(child[i], XtNwidth, &w, XtNheight, &h, NULL);
        assert(w > 0 && h > 0);
    }

    Position x[4], y[4];
    for (int i = 0; i < 4; i++) {
        XtVaGetValues(child[i], XtNx, &x[i], XtNy, &y[i], NULL);
    }
    assert(x[0] != x[1]);
    assert(y[0] != y[2]);

    assert(x11_errors == 0);
    printf("PASS: %s\n", argv[0]);
    conststr_free();
    m_destruct();
    return 0;
}
