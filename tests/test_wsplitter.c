/*
 * test_wsplitter - Wsplitter two-pane layout, drag actions and geometry
 * clamping.
 *
 * The drag is driven through the widget's own actions with synthetic
 * XButtonEvent/XMotionEvent records, so the test does not depend on a real
 * pointer.  The pointer grab itself is exercised by the visual library test.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <X11/Intrinsic.h>
#include <X11/IntrinsicP.h>
#include <X11/StringDefs.h>
#include <X11/Shell.h>
#include <X11/Xaw/Label.h>
#include <xtcw/Wsplitter.h>
#include <xtcw/WsplitterP.h>

static XtAppContext app;
static Widget toplevel;

static void pump(void)
{
    XSync(XtDisplay(toplevel), False);
    while (XtAppPending(app))
        XtAppProcessEvent(app, XtIMAll);
}

static void geom(Widget w, Dimension *width, Dimension *height,
                 Position *x, Position *y)
{
    XtVaGetValues(w,
                  XtNwidth, width, XtNheight, height,
                  XtNx, x, XtNy, y,
                  NULL);
}

static void drag(Widget split, int start_y, int end_y)
{
    XButtonEvent press;
    XMotionEvent motion;
    XButtonEvent release;

    memset(&press, 0, sizeof press);
    press.type = ButtonPress;
    press.button = Button1;
    press.x = 200;
    press.y = (short)start_y;
    XtCallActionProc(split, "start_drag", (XEvent *)&press, NULL, 0);
    pump();

    memset(&motion, 0, sizeof motion);
    motion.type = MotionNotify;
    motion.x = 200;
    motion.y = (short)end_y;
    XtCallActionProc(split, "do_drag", (XEvent *)&motion, NULL, 0);
    pump();

    memset(&release, 0, sizeof release);
    release.type = ButtonRelease;
    release.button = Button1;
    release.x = 200;
    release.y = (short)end_y;
    XtCallActionProc(split, "end_drag", (XEvent *)&release, NULL, 0);
    pump();
}

int main(int argc, char **argv)
{
    Widget split, top, bottom;
    WsplitterWidget sw;
    Dimension w, h1, h2;
    Position x, y1, y2;
    int div = 6;

    toplevel = XtVaAppInitialize(&app, "TestWSplitter", NULL, 0,
                                 &argc, argv, NULL,
                                 XtNwidth, 400, XtNheight, 300, NULL);

    split = XtVaCreateManagedWidget("split", wsplitterWidgetClass, toplevel,
                                    "vertical", 0,
                                    "fraction", 500,
                                    "dividerWidth", div,
                                    XtNwidth, 400,
                                    XtNheight, 300,
                                    NULL);
    top = XtVaCreateManagedWidget("top", labelWidgetClass, split,
                                  XtNlabel, "Top pane", NULL);
    bottom = XtVaCreateManagedWidget("bottom", labelWidgetClass, split,
                                     XtNlabel, "Bottom pane", NULL);

    XtRealizeWidget(toplevel);
    pump();

    sw = (WsplitterWidget)split;
    assert(sw->wsplitter.vertical == 0);
    assert(sw->wsplitter.fraction == 500);

    geom(top, &w, &h1, &x, &y1);
    geom(bottom, &w, &h2, &x, &y2);
    assert(w == 400);
    assert(h1 == 147);
    assert(y1 == 0);
    assert(y2 == 147 + div);
    assert(h2 == 147);
    assert(h1 + div + h2 == 300);

    /* Drag the divider 60 px down: 500 -> 700 per-mille, 147 -> 205 px. */
    drag(split, 147 + div / 2, 210);
    assert(sw->wsplitter.dragging == False);
    assert(sw->wsplitter.fraction == 700);

    geom(top, &w, &h1, &x, &y1);
    geom(bottom, &w, &h2, &x, &y2);
    assert(h1 == 205);
    assert(h2 == 89);
    assert(h1 + div + h2 == 300);

    /* A very small height must not make Xt configure a 0x0 child. */
    XtVaSetValues(split, "fraction", 50, NULL);
    XtConfigureWidget(split, 0, 0, 400, 11, 0);
    XtConfigureWidget(split, 0, 0, 400, 10, 0);
    pump();
    geom(top, &w, &h1, &x, &y1);
    geom(bottom, &w, &h2, &x, &y2);
    assert(h1 >= 1);
    assert(h2 >= 1);

    printf("test_wsplitter passed\n");
    return 0;
}
