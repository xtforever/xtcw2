/*
 * Benchmark: chunked RetexDocument layout of a large plain-text document.
 *
 * Uses nb.txt when available, otherwise a synthetic document.  Reports
 * wall time, live heap growth, peak RSS and the MLS handle high-water mark.
 * Run it several times; the interesting comparison is between two builds
 * (e.g. before/after an allocation/layout change), not the absolute value.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <malloc.h>
#include <sys/resource.h>
#include "mls.h"
#include "conststr.h"
#include "backend_cairo.h"
#include "retex.h"
#include "hyphen.h"

int print_stacksize(void);

static long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static long heap_in_use_kb(void)
{
    struct mallinfo2 mi = mallinfo2();
    return (long)(mi.uordblks / 1024);
}

static char *read_all(const char *path, int *len)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *s;

    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    s = (char *)malloc((size_t)n + 1);
    if (!s) { fclose(f); return NULL; }
    if (fread(s, 1, (size_t)n, f) != (size_t)n) {
        free(s);
        fclose(f);
        return NULL;
    }
    s[n] = 0;
    *len = (int)n;
    fclose(f);
    return s;
}

static char *make_document(int paragraphs, int lines_per_para, int *len)
{
    size_t cap = (size_t)paragraphs * (size_t)(lines_per_para * 64 + 8);
    char *buf = (char *)malloc(cap);
    size_t pos = 0;
    int p, l;

    if (!buf) return NULL;
    for (p = 0; p < paragraphs; p++) {
        for (l = 0; l < lines_per_para; l++)
            pos += (size_t)snprintf(buf + pos, cap - pos,
                                    "paragraph %d line %d with some text\n",
                                    p, l);
        buf[pos++] = '\n';
    }
    buf[pos] = 0;
    *len = (int)pos;
    return buf;
}

typedef struct { RAtom *a; int n; } Src;

static int src_len(void *ctx) { return ((Src *)ctx)->n; }

static int src_get(void *ctx, int pos, int n, RAtom *out)
{
    Src *s = (Src *)ctx;
    if (pos < 0 || pos >= s->n || n <= 0) return 0;
    if (pos + n > s->n) n = s->n - pos;
    memcpy(out, s->a + pos, (size_t)n * sizeof(RAtom));
    return n;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "nb.txt";
    int len = 0, face;
    char *text = read_all(path, &len);
    Src s;
    RetexAtomSource cb;
    RetexDocument *doc;
    Backend *be;
    long heap_before, heap_after;
    struct rusage ru;
    long long t0, t1;
    int i, rc;

    if (!text) {
        text = make_document(3000, 3, &len);
        if (!text) return 1;
        printf("bench_retex_layout: %s not found, using synthetic document\n",
               path);
    }

    _m_init();
    conststr_init();
    hyphen_init(); /* exclude one-time dictionary load from the measurement */
    be = backend_cairo_create("/tmp/bench_retex_layout.png", 400, 300);
    if (!be) return 1;

    s.n = len;
    s.a = (RAtom *)malloc((size_t)len * sizeof(RAtom));
    if (!s.a) return 1;
    face = conststr_lookup_c("Sans");
    for (i = 0; i < len; i++) {
        s.a[i].kind = RATOM_CHAR;
        s.a[i].cp = (unsigned char)text[i];
        s.a[i].look.face = face;
        s.a[i].look.style = 0;
        s.a[i].look.size = 16.0f;
        s.a[i].look.features = 0;
        s.a[i].payload = 0;
    }
    cb.ctx = &s;
    cb.length = src_len;
    cb.get = src_get;

    heap_before = heap_in_use_kb();
    t0 = now_ms();
    doc = retex_doc_create(be, &cb, 500.0, "Sans", 16.0, RETEX_ALIGN_LEFT);
    rc = doc ? retex_doc_set_atoms(doc, NULL, 0) : -1;
    t1 = now_ms();
    heap_after = heap_in_use_kb();
    getrusage(RUSAGE_SELF, &ru);

    printf("bench_retex_layout: bytes=%d rc=%d layout=%lld ms\n",
           len, rc, t1 - t0);
    printf("bench_retex_layout: lines=%d paragraphs=%d height=%.1f\n",
           doc ? retex_doc_line_count(doc) : -1,
           doc ? retex_doc_paragraph_count(doc) : -1,
           doc ? retex_doc_get_height(doc) : -1.0);
    printf("bench_retex_layout: heap_delta=%ld KB maxrss=%ld KB\n",
           heap_after - heap_before, (long)ru.ru_maxrss);
    printf("bench_retex_layout: ");
    print_stacksize();

    if (doc) retex_doc_free(doc);
    free(s.a);
    free(text);
    be->destroy(be);
    conststr_free();
    _m_destruct();
    return 0;
}
