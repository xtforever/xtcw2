/*
 * Chunked RetexDocument: full layout, accessors and incremental updates must
 * match retex_layout_styled_paras() line-for-line.
 */
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "mls.h"
#include "conststr.h"
#include "backend_cairo.h"
#include "retex.h"

static Backend *g_be;
static int g_sans;

typedef struct {
    RAtom *atoms;
    int n;
} FakeSrc;

static int fake_len(void *ctx) { return ((FakeSrc *)ctx)->n; }

static int fake_get(void *ctx, int pos, int n, RAtom *out)
{
    FakeSrc *s = (FakeSrc *)ctx;
    if (!s || pos < 0 || pos >= s->n || n <= 0)
        return 0;
    if (pos + n > s->n) n = s->n - pos;
    memcpy(out, s->atoms + pos, (size_t)n * sizeof(RAtom));
    return n;
}

static RAtom mkchar(uint32_t cp)
{
    RAtom a;
    a.kind = RATOM_CHAR;
    a.cp = cp;
    a.look.face = g_sans;
    a.look.style = 0;
    a.look.size = 16.0f;
    a.look.features = 0;
    a.payload = 0;
    return a;
}

static RAtom *mk_atoms(const char *s, int *n)
{
    int i, len = (int)strlen(s);
    RAtom *a = (RAtom *)malloc((size_t)(len ? len : 1) * sizeof(RAtom));
    assert(a);
    for (i = 0; i < len; i++)
        a[i] = mkchar((unsigned char)s[i]);
    *n = len;
    return a;
}

static void src_insert(FakeSrc *s, int pos, const char *text)
{
    int i, n = (int)strlen(text);
    RAtom *na = (RAtom *)realloc(s->atoms, (size_t)(s->n + n) * sizeof(RAtom));
    assert(na);
    memmove(na + pos + n, na + pos, (size_t)(s->n - pos) * sizeof(RAtom));
    for (i = 0; i < n; i++)
        na[pos + i] = mkchar((unsigned char)text[i]);
    s->atoms = na;
    s->n += n;
}

static void src_delete(FakeSrc *s, int pos, int n)
{
    assert(pos >= 0 && n >= 0 && pos + n <= s->n);
    memmove(s->atoms + pos, s->atoms + pos + n,
            (size_t)(s->n - pos - n) * sizeof(RAtom));
    s->n -= n;
}

static void src_replace(FakeSrc *s, int pos, int n, const char *text)
{
    src_delete(s, pos, n);
    src_insert(s, pos, text);
}

static void compare_doc_to_full(RetexDocument *doc, RetexParagraph *full)
{
    int i, nl = retex_paragraph_get_line_count(full);
    int bytes = 0;
    RetexLine a, b;

    assert(retex_doc_line_count(doc) == nl);
    for (i = 0; i < nl; i++) {
        assert(retex_paragraph_get_line(full, i, &a));
        assert(retex_doc_get_line(doc, i, &b));
        assert(fabs(a.y - b.y) < 0.001);
        assert(fabs(a.height - b.height) < 0.001);
        assert(fabs(a.depth - b.depth) < 0.001);
        assert(a.start_byte == b.start_byte);
        assert(a.end_byte == b.end_byte);
        if (a.end_byte > bytes) bytes = a.end_byte;
    }

    /* caret positions at every byte boundary */
    for (i = 0; i <= bytes; i++) {
        double fx, fy, fh, dx, dy, dh;
        assert(retex_paragraph_get_caret_pos(full, i, &fx, &fy, &fh));
        assert(retex_doc_get_caret_pos(doc, i, &dx, &dy, &dh));
        assert(fabs(fy - dy) < 0.001);
        assert(fabs(fh - dh) < 0.001);
    }

    /* hit-test in the middle of every line */
    for (i = 0; i < nl; i++) {
        double x, y;
        int fo, dobj;
        assert(retex_paragraph_get_line(full, i, &a));
        /* Zero-height blank lines have no interior; probe just below the
         * boundary so both layouts pick the next real line. */
        y = a.y + (a.height > 0.0 ? a.height / 2.0 : 0.5);
        x = 0.0;
        fo = retex_paragraph_get_offset_at(full, x, y);
        dobj = retex_doc_get_offset_at(doc, x, y);
        assert(fo == dobj);
    }
}

static void run_case(const char *text, const RetexParaFormat *fmts, int nfmts)
{
    FakeSrc src;
    RetexAtomSource cb;
    RetexDocument *doc;
    RetexParagraph *full;

    src.atoms = mk_atoms(text, &src.n);
    cb.ctx = &src;
    cb.length = fake_len;
    cb.get = fake_get;

    doc = retex_doc_create(g_be, &cb, 500.0, "Sans", 16.0, RETEX_ALIGN_LEFT);
    assert(doc);
    assert(retex_doc_set_atoms(doc, fmts, nfmts) == 0);
    full = retex_layout_styled_paras(g_be, src.atoms, src.n, 500.0, "Sans",
                                     16.0, fmts, nfmts, RETEX_ALIGN_LEFT);
    assert(full);
    compare_doc_to_full(doc, full);

    retex_paragraph_free(full);
    retex_doc_free(doc);
    free(src.atoms);
}

static void test_full_layouts(void)
{
    RetexParaFormat f[4];

    memset(f, 0, sizeof(f));
    f[0].space_before = 6.0;
    f[0].space_after = 4.0;
    f[1].space_before = 2.0;
    f[2].indent_left = 12.0;
    f[3].space_after = 8.0;

    run_case("", NULL, 0);
    run_case("\n", NULL, 0);
    run_case("\n\n", NULL, 0);
    run_case("abc", NULL, 0);
    run_case("abc\n", NULL, 0);
    run_case("aa\nbb\n\ncc", f, 2);
    run_case("\n\naa\n\ncc\ndd\n\n\nee", f, 3);
    run_case("one\n\ntwo\n\nthree\n\nfour", f, 4);
    printf("test_full_layouts passed\n");
}

static void test_incremental(void)
{
    const char *base = "alpha\nbeta\n\ngamma\ndelta\n\nepsilon";
    FakeSrc src;
    RetexAtomSource cb;
    RetexDocument *doc;
    RetexParaFormat f[4];
    RetexParagraph *full;

    memset(f, 0, sizeof(f));
    f[0].space_after = 3.0;
    f[1].space_before = 2.0;
    f[2].indent_left = 10.0;
    f[3].space_after = 5.0;

    src.atoms = mk_atoms(base, &src.n);
    cb.ctx = &src;
    cb.length = fake_len;
    cb.get = fake_get;
    doc = retex_doc_create(g_be, &cb, 500.0, "Sans", 16.0, RETEX_ALIGN_LEFT);
    assert(doc && retex_doc_set_atoms(doc, f, 4) == 0);

    /* insert inside a paragraph: other chunks must be reused */
    src_insert(&src, 2, "XYZ");
    assert(retex_doc_update(doc, 2, 0, 3, f, 4) == 0);
    assert(retex_doc_reuse_count(doc) > 0);
    full = retex_layout_styled_paras(g_be, src.atoms, src.n, 500.0, "Sans",
                                     16.0, f, 4, RETEX_ALIGN_LEFT);
    assert(full);
    compare_doc_to_full(doc, full);
    retex_paragraph_free(full);

    /* insert a newline: splits a paragraph, forces a full boundary scan */
    src_insert(&src, 7, "\n");
    assert(retex_doc_update(doc, 7, 0, 1, f, 4) == 0);
    full = retex_layout_styled_paras(g_be, src.atoms, src.n, 500.0, "Sans",
                                     16.0, f, 4, RETEX_ALIGN_LEFT);
    assert(full);
    compare_doc_to_full(doc, full);
    retex_paragraph_free(full);

    /* delete a range spanning a blank line: paragraphs merge */
    src_delete(&src, 8, 3);
    assert(retex_doc_update(doc, 8, 3, 0, f, 4) == 0);
    full = retex_layout_styled_paras(g_be, src.atoms, src.n, 500.0, "Sans",
                                     16.0, f, 4, RETEX_ALIGN_LEFT);
    assert(full);
    compare_doc_to_full(doc, full);
    retex_paragraph_free(full);

    /* replace with the same length (formatting-style) */
    src_replace(&src, 1, 2, "QQ");
    assert(retex_doc_update(doc, 1, 2, 2, f, 4) == 0);
    full = retex_layout_styled_paras(g_be, src.atoms, src.n, 500.0, "Sans",
                                     16.0, f, 4, RETEX_ALIGN_LEFT);
    assert(full);
    compare_doc_to_full(doc, full);
    retex_paragraph_free(full);

    /* paragraph formatting relayout */
    f[0].align = RETEX_ALIGN_CENTER;
    assert(retex_doc_relayout_paragraphs(doc, 0, 0, f, 4) == 0);
    full = retex_layout_styled_paras(g_be, src.atoms, src.n, 500.0, "Sans",
                                     16.0, f, 4, RETEX_ALIGN_LEFT);
    assert(full);
    compare_doc_to_full(doc, full);
    retex_paragraph_free(full);

    /* delete everything */
    src_delete(&src, 0, src.n);
    assert(retex_doc_update(doc, 0, (int)strlen("alpha"), 0, f, 4) == 0);
    full = retex_layout_styled_paras(g_be, src.atoms, src.n, 500.0, "Sans",
                                     16.0, f, 4, RETEX_ALIGN_LEFT);
    assert(full);
    compare_doc_to_full(doc, full);
    retex_paragraph_free(full);

    retex_doc_free(doc);
    free(src.atoms);
    printf("test_incremental passed\n");
}

static void test_paragraph_accessors(void)
{
    FakeSrc src;
    RetexAtomSource cb;
    RetexDocument *doc;

    src.atoms = mk_atoms("\n\naa\n\nbb", &src.n);
    cb.ctx = &src;
    cb.length = fake_len;
    cb.get = fake_get;
    doc = retex_doc_create(g_be, &cb, 500.0, "Sans", 16.0, RETEX_ALIGN_LEFT);
    assert(doc && retex_doc_set_atoms(doc, NULL, 0) == 0);
    assert(retex_doc_paragraph_count(doc) == 2);
    assert(retex_doc_paragraph_start(doc, 0) == 2);
    assert(retex_doc_paragraph_start(doc, 1) == 6);
    retex_doc_free(doc);
    free(src.atoms);
    printf("test_paragraph_accessors passed\n");
}

int main(void)
{
    m_init();
    conststr_init();
    g_sans = conststr_lookup_c("Sans");
    g_be = backend_cairo_create("/tmp/test_retex_doc.png", 400, 300);
    assert(g_be != NULL);

    test_full_layouts();
    test_incremental();
    test_paragraph_accessors();

    g_be->destroy(g_be);
    conststr_free();
    m_destruct();
    printf("All retex doc tests passed\n");
    return 0;
}
