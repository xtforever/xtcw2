/*
 * Benchmark: Wbravo insert/delete on a large multi-paragraph document.
 *
 * The old implementation re-laid out the whole document per keystroke
 * (~400 ms on a 27 KB file).  The chunked RetexDocument path should stay
 * well below that; this benchmark prints timings and asserts a loose bound
 * so a regression to full-document layout is caught.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <X11/Intrinsic.h>
#include <X11/StringDefs.h>
#include "Wbravo.h"

static Widget ed;
static XtAppContext app;

static void pump(void)
{
    XSync(XtDisplay(ed), False);
    while (XtAppPending(app))
        XtAppProcessEvent(app, XtIMAll);
}

static long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static char *make_document(int paragraphs, int lines_per_para)
{
    size_t cap = (size_t)paragraphs * (lines_per_para * 64 + 8);
    char *buf = (char *)malloc(cap);
    size_t pos = 0;
    int p, l;

    if (!buf) return NULL;
    buf[0] = 0;
    for (p = 0; p < paragraphs; p++) {
        for (l = 0; l < lines_per_para; l++) {
            pos += (size_t)snprintf(buf + pos, cap - pos,
                                    "paragraph %d line %d with some text\n",
                                    p, l);
        }
        buf[pos++] = '\n';   /* blank line separates paragraphs */
    }
    buf[pos] = 0;
    return buf;
}

int main(int argc, char **argv)
{
    Widget toplevel;
    String ins[1];
    char *text;
    int i, iters = 100;
    long long t0, t1, insert_ms, delete_ms;

    text = make_document(200, 3);
    if (!text) return 1;

    toplevel = XtVaAppInitialize(&app, "BenchWbravo", NULL, 0,
                                 &argc, argv, NULL,
                                 XtNwidth, 900, XtNheight, 700, NULL);
    ed = XtVaCreateManagedWidget("ed", wbravoWidgetClass, toplevel,
                                 XtNwidth, 880, XtNheight, 680,
                                 XtNtext, text,
                                 NULL);
    XtRealizeWidget(toplevel);
    pump();

    /* Warm up. */
    ins[0] = (String)"x";
    XtCallActionProc(ed, (String)"move_end", NULL, NULL, 0);
    for (i = 0; i < 5; i++) {
        XtCallActionProc(ed, (String)"insert_text", NULL, ins, 1);
        XtCallActionProc(ed, (String)"delete_backward", NULL, NULL, 0);
    }
    pump();

    t0 = now_ms();
    for (i = 0; i < iters; i++) {
        XtCallActionProc(ed, (String)"insert_text", NULL, ins, 1);
        pump();
    }
    t1 = now_ms();
    insert_ms = t1 - t0;

    t0 = now_ms();
    for (i = 0; i < iters; i++) {
        XtCallActionProc(ed, (String)"delete_backward", NULL, NULL, 0);
        pump();
    }
    t1 = now_ms();
    delete_ms = t1 - t0;

    printf("bench_wbravo: %d inserts in %lld ms (%.2f ms/edit)\n",
           iters, insert_ms, (double)insert_ms / iters);
    printf("bench_wbravo: %d deletes in %lld ms (%.2f ms/edit)\n",
           iters, delete_ms, (double)delete_ms / iters);

    XtDestroyWidget(toplevel);
    free(text);

    /* Loose regression bound: the old full-document relayout was ~400 ms
     * per edit; even a slow machine should stay well under 100 ms. */
    if ((double)insert_ms / iters > 100.0 ||
        (double)delete_ms / iters > 100.0) {
        fprintf(stderr, "bench_wbravo: edit cost too high\n");
        return 1;
    }
    printf("bench_wbravo passed\n");
    return 0;
}
