/*
 * Wbravo resize regression test.
 *
 * Loads the large Nibelungenlied text (nb.txt) when available, scrolls a few
 * pages, then resizes the window through narrow/wide and short/tall sizes.
 * This used to trigger a full retex relayout for every ConfigureNotify (and
 * historically an endless geometry negotiation).  Height-only resizes must
 * not change the layout width or rebuild the document.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <X11/Intrinsic.h>
#include <X11/IntrinsicP.h>
#include <X11/StringDefs.h>
#include <X11/Xft/Xft.h>
#include "rtable.h"
#include "conststr.h"
#include "retex.h"
#include "Wbravo.h"
#include "WbravoP.h"

extern int trace_level;

static Widget ed;
static Widget toplevel;
static XtAppContext app;

static void pump(void)
{
    XSync(XtDisplay(ed), False);
    while (XtAppPending(app))
        XtAppProcessEvent(app, XtIMAll);
}

static char *read_file(const char *path)
{
    FILE *fp;
    long size;
    char *buf;

    fp = fopen(path, "rb");
    if (!fp)
        return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    size = ftell(fp);
    if (size < 0 || fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return NULL; }
    buf = (char *)malloc((size_t)size + 1);
    if (!buf) { fclose(fp); return NULL; }
    if (fread(buf, 1, (size_t)size, fp) != (size_t)size) {
        free(buf);
        fclose(fp);
        return NULL;
    }
    buf[size] = '\0';
    fclose(fp);
    return buf;
}

static void resize(int width, int height)
{
    XtResizeWidget(toplevel, (Dimension)width, (Dimension)height, 0);
    pump();
}

int main(int argc, char **argv)
{
    char *text = read_file("../nb.txt");
    WbravoWidget edw;
    int layout_width, i;
    String p[1];

    if (!text)
        text = read_file("nb.txt");
    if (!text) {
        printf("test_wbravo_resize: skipped (nb.txt not found)\n");
        return 0;
    }

    trace_level = 101;
    toplevel = XtVaAppInitialize(&app, "TestWbravoResize", NULL, 0,
                                 &argc, argv, NULL,
                                 XtNwidth, 820, XtNheight, 560, NULL);
    ed = XtVaCreateManagedWidget("ed", wbravoWidgetClass, toplevel,
                                 XtNwidth, 800, XtNheight, 520,
                                 XtNtext, text,
                                 NULL);
    XtRealizeWidget(toplevel);
    pump();
    edw = (WbravoWidget)ed;
    layout_width = edw->wbravo.layout_width;

    /* Match the original report: scroll a few pages before resizing. */
    for (i = 0; i < 20; i++) {
        XtCallActionProc(ed, (String)"page_down", NULL, NULL, 0);
        pump();
    }

    /* Mouse selection: 200 motion events must coalesce their redraws.  A
     * per-event redraw made selecting text in nb.txt take several seconds. */
    {
        XEvent ev;
        int before, after;

        memset(&ev, 0, sizeof(ev));
        ev.type = ButtonPress;
        ev.xbutton.x = 100;
        ev.xbutton.y = 60;
        XtCallActionProc(ed, (String)"set_cursor", &ev, NULL, 0);
        pump();

        /* Settle any pending expose timer, then start from a clean state.  A
         * regression where schedule_redraw() does not set render_pending
         * would otherwise be hidden by an unrelated pending expose. */
        usleep(200000);
        pump();
        if (edw->wbravo.expose_timer) {
            XtRemoveTimeOut(edw->wbravo.expose_timer);
            edw->wbravo.expose_timer = 0;
        }
        edw->wbravo.render_pending = False;

#ifdef MLS_DEBUG
        before = edw->wbravo.dbg_redraw_count;
#endif
        for (i = 0; i < 200; i++) {
            ev.type = MotionNotify;
            ev.xbutton.state = Button1Mask;
            ev.xbutton.x = 100 + (i * 700) / 200;
            ev.xbutton.y = 60 + (i * 800) / 200;
            XtCallActionProc(ed, (String)"extend_selection", &ev, NULL, 0);
        }
#ifdef MLS_DEBUG
        after = edw->wbravo.dbg_redraw_count;
        if (after - before > 10) {
            fprintf(stderr,
                    "test_wbravo_resize: selection drag triggered %d redraws "
                    "for 200 motion events (coalescing broken)\n",
                    after - before);
            return 1;
        }
#endif
        if (edw->wbravo.caret_cp == edw->wbravo.anchor_cp) {
            fprintf(stderr,
                    "test_wbravo_resize: selection drag did not extend "
                    "selection\n");
            return 1;
        }
#ifdef MLS_DEBUG
        usleep(150000);
        pump();
        if (edw->wbravo.dbg_redraw_count <= after) {
            fprintf(stderr,
                    "test_wbravo_resize: coalesced selection redraw never "
                    "ran\n");
            return 1;
        }
#endif
    }

    /* Height-only changes must not rebuild the retex document. */
    for (i = 400; i <= 1200; i += 200) {
        resize(820, i);
        if (edw->wbravo.layout_width != layout_width) {
            fprintf(stderr,
                    "test_wbravo_resize: height-only resize changed layout "
                    "width %d -> %d\n",
                    layout_width, edw->wbravo.layout_width);
            return 1;
        }
    }

    /* Width changes do require a new layout, but must not crash. */
    {
        static const int sizes[][2] = {
            { 300, 900 }, { 1200, 300 }, { 2000, 2000 },
            { 350, 180 }, { 900, 700 }, { 1600, 1200 },
            { 250, 240 }, { 1000, 800 }, { 700, 500 },
            { 1, 1 }, { 1990, 1990 }
        };
        for (i = 0; i < (int)(sizeof(sizes) / sizeof(sizes[0])); i++) {
            resize(sizes[i][0], sizes[i][1]);
            if (!edw->wbravo.doc_ptr) {
                fprintf(stderr,
                        "test_wbravo_resize: no document after resize %dx%d\n",
                        sizes[i][0], sizes[i][1]);
                return 1;
            }
        }
    }

    /* Insert/delete after resizing and resize again: chunk reuse followed by
     * a full rebuild is another path that used to be fragile. */
    p[0] = (String)"1000";
    XtCallActionProc(ed, (String)"set_caret", NULL, p, 1);
    pump();
    p[0] = (String)"X";
    XtCallActionProc(ed, (String)"insert_text", NULL, p, 1);
    pump();
    XtCallActionProc(ed, (String)"delete_backward", NULL, NULL, 0);
    pump();
    resize(900, 600);

    XtDestroyWidget(toplevel);
    free(text);
    printf("test_wbravo_resize passed\n");
    return 0;
}
