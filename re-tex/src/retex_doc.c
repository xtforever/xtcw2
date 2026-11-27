/*
 * Chunked document layout for retex.
 *
 * A RetexDocument splits a document into one chunk per blank-line-separated
 * paragraph (plus a chunk for leading blank lines) and lays out each chunk
 * independently.  Edits re-lay out only the chunks that overlap the changed
 * atom range; all other chunks reuse their existing RetexParagraph.
 *
 * Atoms are read from the caller through RetexAtomSource, so the document
 * does not duplicate the editor's piece table.
 */
#include "retex.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    int atom_start, atom_end;
    int byte_start, byte_end;
    RetexParagraph *para;
    int line_start, nlines;
    double y;
    RetexParaFormat fmt;
    int para_index;   /* -1 for leading-blank / synthetic chunks */
    int is_last;
    int reused;       /* borrowed from the previous chunk array */
} RetexChunk;

struct RetexDocument {
    Backend *be;
    RetexAtomSource src;
    double width_pt;
    char *font_face;
    double font_size_pt;
    RetexAlign align;

    RAtom *scratch;
    int scratch_cap;

    RetexChunk *chunks;
    int nchunks, chunk_cap;

    int *para_starts;
    int npara, para_cap;

    int total_lines;
    double height, width;

    int sel_start, sel_end;   /* global byte offsets, end exclusive */
    int reuse_count;
};

/* UTF-8 byte length of an atom (objects are U+FFFC). */
static int atom_utf8_len(const RAtom *a)
{
    uint32_t c = (a->kind == RATOM_CHAR) ? a->cp : 0xFFFC;
    if (c < 0x80) return 1;
    if (c < 0x800) return 2;
    if (c < 0x10000) return 3;
    return 4;
}

static int segment_blank(const RAtom *atoms, int i, int j)
{
    for (; i < j; i++) {
        if (atoms[i].kind != RATOM_CHAR) return 0;
        if (atoms[i].cp != ' ' && atoms[i].cp != '\t' && atoms[i].cp != '\r')
            return 0;
    }
    return 1;
}

static RetexParaFormat default_fmt(RetexDocument *doc)
{
    RetexParaFormat f;
    memset(&f, 0, sizeof(f));
    f.align = (int)doc->align;
    return f;
}

static RetexParaFormat fmt_at(const RetexParaFormat *fmts, int nfmts, int idx,
                              RetexAlign align)
{
    RetexParaFormat f;
    if (fmts && idx >= 0 && idx < nfmts)
        return fmts[idx];
    memset(&f, 0, sizeof(f));
    f.align = (int)align;
    return f;
}

static int ensure_scratch(RetexDocument *doc, int n)
{
    int nc;
    RAtom *nb;
    if (n <= doc->scratch_cap) return 0;
    nc = doc->scratch_cap ? doc->scratch_cap : 64;
    while (nc < n) nc *= 2;
    nb = (RAtom *)realloc(doc->scratch, (size_t)nc * sizeof(RAtom));
    if (!nb) return -1;
    doc->scratch = nb;
    doc->scratch_cap = nc;
    return 0;
}

static int ensure_para_starts(RetexDocument *doc, int n)
{
    int nc;
    int *nb;
    if (n <= doc->para_cap) return 0;
    nc = doc->para_cap ? doc->para_cap : 8;
    while (nc < n) nc *= 2;
    nb = (int *)realloc(doc->para_starts, (size_t)nc * sizeof(int));
    if (!nb) return -1;
    doc->para_starts = nb;
    doc->para_cap = nc;
    return 0;
}

static void free_chunk_paras(RetexChunk *chunks, int n)
{
    int i;
    if (!chunks) return;
    for (i = 0; i < n; i++) {
        if (chunks[i].para) {
            retex_paragraph_free(chunks[i].para);
            chunks[i].para = NULL;
        }
    }
}

static void recompute_offsets(RetexDocument *doc)
{
    int c, i;
    int byte = 0, line = 0;
    double width = 0.0;
    double y = 0.0;

    for (c = 0; c < doc->nchunks; c++) {
        RetexChunk *ch = &doc->chunks[c];
        int len = 0;
        double w;

        ch->line_start = line;
        ch->nlines = retex_paragraph_get_line_count(ch->para);
        ch->byte_start = byte;
        for (i = ch->atom_start; i < ch->atom_end; i++)
            len += atom_utf8_len(&doc->scratch[i]);
        ch->byte_end = byte + len;
        byte = ch->byte_end;
        line += ch->nlines;

        w = retex_paragraph_get_width(ch->para);
        if (w > width) width = w;
    }

    doc->total_lines = line;
    doc->width = width;
    doc->height = 0.0;

    for (c = 0; c < doc->nchunks; c++) {
        RetexChunk *ch = &doc->chunks[c];
        RetexLine last;

        ch->y = y;
        if (ch->nlines <= 0) {
            if (c + 1 >= doc->nchunks)
                doc->height = y;
            continue;
        }
        retex_paragraph_get_line(ch->para, ch->nlines - 1, &last);

        if (c + 1 < doc->nchunks) {
            RetexChunk *nx = &doc->chunks[c + 1];
            RetexLine next;
            double bottom = last.y + last.height;
            double sa = (ch->para_index >= 0) ? ch->fmt.space_after : 0.0;
            double sb = (nx->para_index >= 0) ? nx->fmt.space_before : 0.0;
            double glue;

            if (retex_paragraph_get_line(nx->para, 0, &next)) {
                double next_h = next.height - next.depth;
                glue = doc->font_size_pt * 1.2 - last.depth - next_h;
                if (glue < doc->font_size_pt * 0.1)
                    glue = doc->font_size_pt * 0.1;
                y = ch->y + bottom + glue + (sa > sb ? sa - sb : 0.0);
            } else {
                y = ch->y + bottom;
            }
        } else {
            doc->height = ch->y + last.y + last.height;
        }
    }
}

typedef struct {
    RetexDocument *doc;
    const RetexParaFormat *fmts;
    int nfmts;
    int dirty_start, dirty_end;
    int reuse;
    int delta;
    RetexChunk *oldchunks;
    int old_nchunks;
    int old_cursor;
    int *old_reused;
    RetexChunk *newchunks;
    int nnew, cap;
} BuildCtx;

static int append_chunk(BuildCtx *ctx, int atom_start, int atom_end,
                        int para_index, int is_last, RetexParaFormat fmt)
{
    RetexDocument *doc = ctx->doc;
    RetexChunk c;
    const RAtom *atoms;
    int i;

    memset(&c, 0, sizeof(c));
    c.atom_start = atom_start;
    c.atom_end = atom_end;
    c.para_index = para_index;
    c.is_last = is_last;
    c.fmt = fmt;

    if (ctx->reuse) {
        int overlaps = (atom_start < ctx->dirty_end &&
                        atom_end > ctx->dirty_start);
        if (!overlaps) {
            int old_start, old_end;
            if (atom_start >= ctx->dirty_end) {
                old_start = atom_start - ctx->delta;
                old_end = atom_end - ctx->delta;
            } else {
                old_start = atom_start;
                old_end = atom_end;
            }
            /* New chunks and their expected old ranges are monotonic, so a
             * single forward cursor replaces the O(chunks^2) scan. */
            while (ctx->old_cursor < ctx->old_nchunks &&
                   ctx->oldchunks[ctx->old_cursor].atom_start < old_start)
                ctx->old_cursor++;
            if (ctx->old_cursor < ctx->old_nchunks) {
                RetexChunk *o = &ctx->oldchunks[ctx->old_cursor];
                if (o->para && !ctx->old_reused[ctx->old_cursor] &&
                    o->atom_start == old_start && o->atom_end == old_end &&
                    memcmp(&o->fmt, &c.fmt, sizeof(c.fmt)) == 0) {
                    c.para = o->para;
                    c.reused = 1;
                    ctx->old_reused[ctx->old_cursor] = 1;
                    ctx->old_cursor++;
                    doc->reuse_count++;
                }
            }
        }
    }

    atoms = (atom_end > atom_start) ? doc->scratch + atom_start : NULL;
    if (!c.para) {
        c.para = retex_layout_paragraph(doc->be, atoms, atom_end - atom_start,
                                        doc->width_pt, doc->font_face,
                                        doc->font_size_pt,
                                        para_index >= 0 ? &c.fmt : NULL,
                                        doc->align, is_last);
        if (!c.para) return -1;
    }

    if (ctx->nnew >= ctx->cap) {
        int nc = ctx->cap ? ctx->cap * 2 : 8;
        RetexChunk *nb = (RetexChunk *)realloc(ctx->newchunks,
                                               (size_t)nc * sizeof(RetexChunk));
        if (!nb) {
            if (!c.reused) retex_paragraph_free(c.para);
            return -1;
        }
        ctx->newchunks = nb;
        ctx->cap = nc;
    }
    ctx->newchunks[ctx->nnew++] = c;
    return 0;
}

static int build_doc(RetexDocument *doc, int dirty_start, int dirty_end,
                     int reuse, int delta,
                     const RetexParaFormat *fmts, int nfmts)
{
    int natoms, npara, i;
    int leading = 0, all_blank = 0;
    int *starts = NULL;
    int *old_reused = NULL;
    RetexChunk *oldchunks = doc->chunks;
    int old_nchunks = doc->nchunks;
    BuildCtx ctx;

    natoms = doc->src.length(doc->src.ctx);
    if (natoms < 0) return -1;
    if (ensure_scratch(doc, natoms) != 0) return -1;
    if (natoms > 0) {
        int got = doc->src.get(doc->src.ctx, 0, natoms, doc->scratch);
        if (got != natoms) return -1;
    }

    npara = retex_paragraphs(doc->scratch, natoms, NULL, 0);
    if (npara < 1) npara = 1;
    starts = (int *)malloc((size_t)npara * sizeof(int));
    if (!starts) return -1;
    if (natoms > 0)
        retex_paragraphs(doc->scratch, natoms, starts, npara);
    else
        starts[0] = 0;

    if (natoms > 0 && starts[0] > 0)
        leading = 1;
    if (natoms > 0 && npara == 1 && starts[0] == 0) {
        int j = 0;
        while (j < natoms &&
               !(doc->scratch[j].kind == RATOM_CHAR &&
                 doc->scratch[j].cp == '\n'))
            j++;
        if (segment_blank(doc->scratch, 0, j))
            all_blank = 1;
    }

    memset(&ctx, 0, sizeof(ctx));
    ctx.doc = doc;
    ctx.fmts = fmts;
    ctx.nfmts = nfmts;
    ctx.dirty_start = dirty_start;
    ctx.dirty_end = dirty_end;
    ctx.reuse = reuse;
    ctx.delta = delta;
    ctx.oldchunks = oldchunks;
    ctx.old_nchunks = old_nchunks;

    if (reuse && old_nchunks > 0) {
        old_reused = (int *)calloc((size_t)old_nchunks, sizeof(int));
        if (!old_reused) {
            free(starts);
            return -1;
        }
        ctx.old_reused = old_reused;
    }

    if (natoms == 0) {
        if (append_chunk(&ctx, 0, 0, -1, 1, default_fmt(doc)) != 0)
            goto fail;
    } else if (all_blank) {
        if (append_chunk(&ctx, 0, natoms, -1, 1, default_fmt(doc)) != 0)
            goto fail;
    } else {
        if (leading) {
            if (append_chunk(&ctx, 0, starts[0], -1, 0,
                             default_fmt(doc)) != 0)
                goto fail;
        }
        for (i = 0; i < npara; i++) {
            int s = starts[i];
            int e = (i + 1 < npara) ? starts[i + 1] : natoms;
            RetexParaFormat f = fmt_at(fmts, nfmts, i, doc->align);
            int islast = (i == npara - 1);
            if (append_chunk(&ctx, s, e, i, islast, f) != 0)
                goto fail;
        }
    }

    /* Success: release old paragraphs that were not reused. */
    if (oldchunks) {
        for (i = 0; i < old_nchunks; i++) {
            if (oldchunks[i].para && (!old_reused || !old_reused[i]))
                retex_paragraph_free(oldchunks[i].para);
        }
    }
    free(old_reused);
    free(oldchunks);

    doc->chunks = ctx.newchunks;
    doc->nchunks = ctx.nnew;
    doc->chunk_cap = ctx.cap;

    if (ensure_para_starts(doc, npara) != 0) {
        doc->npara = 0;
        free(starts);
        recompute_offsets(doc);
        return -1;
    }
    memcpy(doc->para_starts, starts, (size_t)npara * sizeof(int));
    doc->npara = npara;
    free(starts);
    recompute_offsets(doc);
    return 0;

fail:
    /* Reused paragraphs are still owned by the old chunk array. */
    if (ctx.newchunks) {
        for (i = 0; i < ctx.nnew; i++)
            if (!ctx.newchunks[i].reused)
                retex_paragraph_free(ctx.newchunks[i].para);
        free(ctx.newchunks);
    }
    free(old_reused);
    free(starts);
    return -1;
}

static int find_chunk_by_line(RetexDocument *doc, int index)
{
    int lo = 0, hi = doc->nchunks - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        RetexChunk *ch = &doc->chunks[mid];
        if (index < ch->line_start)
            hi = mid - 1;
        else if (index >= ch->line_start + ch->nlines)
            lo = mid + 1;
        else
            return mid;
    }
    return -1;
}

static int find_chunk_by_byte(RetexDocument *doc, int byte)
{
    int lo = 0, hi = doc->nchunks - 1;
    if (byte < 0) byte = 0;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        RetexChunk *ch = &doc->chunks[mid];
        if (byte < ch->byte_start)
            hi = mid - 1;
        else if (byte >= ch->byte_end)
            lo = mid + 1;
        else
            return mid;
    }
    return doc->nchunks > 0 ? doc->nchunks - 1 : -1;
}

RetexDocument *retex_doc_create(Backend *be, const RetexAtomSource *src,
                                double width_pt, const char *font_face,
                                double font_size_pt, RetexAlign align)
{
    RetexDocument *doc;

    if (!src || !src->length || !src->get)
        return NULL;
    doc = (RetexDocument *)calloc(1, sizeof(RetexDocument));
    if (!doc) return NULL;
    doc->be = be;
    doc->src = *src;
    doc->width_pt = width_pt;
    doc->font_face = strdup(font_face ? font_face : "Sans");
    if (!doc->font_face) {
        free(doc);
        return NULL;
    }
    doc->font_size_pt = font_size_pt;
    doc->align = align;
    doc->sel_start = doc->sel_end = 0;
    return doc;
}

void retex_doc_free(RetexDocument *doc)
{
    if (!doc) return;
    free_chunk_paras(doc->chunks, doc->nchunks);
    free(doc->chunks);
    free(doc->para_starts);
    free(doc->scratch);
    free(doc->font_face);
    free(doc);
}

void retex_doc_set_backend(RetexDocument *doc, Backend *be)
{
    if (doc) doc->be = be;
}

void retex_doc_set_style(RetexDocument *doc, double width_pt,
                         const char *font_face, double font_size_pt,
                         RetexAlign align)
{
    if (!doc) return;
    doc->width_pt = width_pt;
    doc->font_size_pt = font_size_pt;
    doc->align = align;
    if (font_face) {
        char *nf = strdup(font_face);
        if (nf) {
            free(doc->font_face);
            doc->font_face = nf;
        }
    }
}

int retex_doc_set_atoms(RetexDocument *doc, const RetexParaFormat *fmts,
                        int nfmts)
{
    if (!doc) return -1;
    doc->reuse_count = 0;
    return build_doc(doc, 0, 0, 0, 0, fmts, nfmts);
}

int retex_doc_update(RetexDocument *doc, int edit_pos, int old_len, int new_len,
                     const RetexParaFormat *fmts, int nfmts)
{
    int dirty_start, dirty_end, delta;

    if (!doc) return -1;
    if (edit_pos < 0) edit_pos = 0;
    if (old_len < 0) old_len = 0;
    if (new_len < 0) new_len = 0;

    dirty_start = edit_pos - 1;
    if (dirty_start < 0) dirty_start = 0;
    dirty_end = edit_pos + (old_len > new_len ? old_len : new_len) + 1;
    delta = new_len - old_len;

    doc->reuse_count = 0;
    return build_doc(doc, dirty_start, dirty_end, 1, delta, fmts, nfmts);
}

int retex_doc_relayout_paragraphs(RetexDocument *doc, int p0, int p1,
                                  const RetexParaFormat *fmts, int nfmts)
{
    int natoms, i, c;

    if (!doc) return -1;
    if (p0 < 0) p0 = 0;
    if (p1 < p0) p1 = p0;
    if (p1 >= doc->npara) p1 = doc->npara - 1;
    if (p1 < 0) return 0;

    natoms = doc->src.length(doc->src.ctx);
    if (natoms < 0) return -1;
    if (ensure_scratch(doc, natoms) != 0) return -1;
    if (natoms > 0)
        doc->src.get(doc->src.ctx, 0, natoms, doc->scratch);

    for (i = p0; i <= p1; i++) {
        for (c = 0; c < doc->nchunks; c++) {
            RetexChunk *ch = &doc->chunks[c];
            RetexParaFormat f;
            RetexParagraph *np;
            const RAtom *atoms;

            if (ch->para_index != i)
                continue;
            f = fmt_at(fmts, nfmts, i, doc->align);
            atoms = (ch->atom_end > ch->atom_start)
                        ? doc->scratch + ch->atom_start : NULL;
            np = retex_layout_paragraph(doc->be, atoms,
                                        ch->atom_end - ch->atom_start,
                                        doc->width_pt, doc->font_face,
                                        doc->font_size_pt, &f, doc->align,
                                        ch->is_last);
            if (!np) return -1;
            retex_paragraph_free(ch->para);
            ch->para = np;
            ch->fmt = f;
            break;
        }
    }
    recompute_offsets(doc);
    return 0;
}

int retex_doc_line_count(RetexDocument *doc)
{
    return doc ? doc->total_lines : 0;
}

int retex_doc_get_line(RetexDocument *doc, int index, RetexLine *out)
{
    int c, l;
    RetexChunk *ch;

    if (!doc || !out) return 0;
    c = find_chunk_by_line(doc, index);
    if (c < 0) return 0;
    ch = &doc->chunks[c];
    l = index - ch->line_start;
    if (!retex_paragraph_get_line(ch->para, l, out))
        return 0;
    out->y += ch->y;
    if (out->start_byte >= 0)
        out->start_byte += ch->byte_start;
    if (out->end_byte >= 0)
        out->end_byte += ch->byte_start;
    return 1;
}

int retex_doc_get_caret_pos(RetexDocument *doc, int byte_offset,
                            double *x, double *y, double *height)
{
    int c, l, found_c = -1, found_l = -1, local;

    if (!doc || doc->nchunks <= 0) return 0;
    if (byte_offset < 0) byte_offset = 0;

    /* Match the full layout: pick the first line whose end_byte covers the
     * offset; blank lines (end_byte == -1) never match. */
    for (c = 0; c < doc->nchunks; c++) {
        RetexChunk *ch = &doc->chunks[c];
        for (l = 0; l < ch->nlines; l++) {
            RetexLine line;
            int end;
            if (!retex_paragraph_get_line(ch->para, l, &line))
                continue;
            if (line.end_byte < 0)
                continue;
            end = line.end_byte + ch->byte_start;
            if (byte_offset <= end) {
                found_c = c;
                found_l = l;
                goto found;
            }
        }
    }
    /* Past the last source line: use the final line. */
    if (doc->nchunks > 0) {
        found_c = doc->nchunks - 1;
        found_l = doc->chunks[found_c].nlines - 1;
    }

found:
    if (found_c < 0 || found_l < 0) return 0;
    local = byte_offset - doc->chunks[found_c].byte_start;
    if (local < 0) local = 0;
    if (!retex_paragraph_get_caret_pos(doc->chunks[found_c].para, local,
                                       x, y, height))
        return 0;
    if (y) *y += doc->chunks[found_c].y;
    return 1;
}

int retex_doc_get_offset_at(RetexDocument *doc, double x, double y)
{
    int c, l, found_c = -1;
    int local;

    if (!doc || doc->nchunks <= 0) return -1;

    /* Search the aggregated line list so a y in a blank line or a
     * space_before/after gap resolves to the same line as a full layout. */
    for (c = 0; c < doc->nchunks; c++) {
        RetexChunk *ch = &doc->chunks[c];
        for (l = 0; l < ch->nlines; l++) {
            RetexLine line;
            double ly;
            if (!retex_paragraph_get_line(ch->para, l, &line))
                continue;
            ly = ch->y + line.y;
            if (y < ly || y < ly + line.height) {
                found_c = c;
                goto found;
            }
            found_c = c;
        }
    }

found:
    if (found_c < 0) return -1;
    local = retex_paragraph_get_offset_at(doc->chunks[found_c].para, x,
                                          y - doc->chunks[found_c].y);
    if (local < 0)
        return -1;
    return local + doc->chunks[found_c].byte_start;
}

void retex_doc_set_selection(RetexDocument *doc, int start, int end)
{
    if (!doc) return;
    doc->sel_start = start;
    doc->sel_end = end;
}

void retex_doc_render_range(RetexDocument *doc, Backend *be,
                            int first_line, int last_line,
                            double x, double y,
                            const RendererColors *colors, int reverse_mode)
{
    int c, c0, c1, lf;
    double y0;
    RetexLine line;

    if (!doc || !be || doc->nchunks <= 0) return;
    if (first_line < 0) first_line = 0;
    if (last_line >= doc->total_lines) last_line = doc->total_lines - 1;
    if (last_line < first_line) return;

    c0 = find_chunk_by_line(doc, first_line);
    c1 = find_chunk_by_line(doc, last_line);
    if (c0 < 0) c0 = 0;
    if (c1 < 0) c1 = doc->nchunks - 1;

    lf = first_line - doc->chunks[c0].line_start;
    if (!retex_paragraph_get_line(doc->chunks[c0].para, lf, &line))
        return;
    y0 = doc->chunks[c0].y + line.y;

    for (c = c0; c <= c1; c++) {
        RetexChunk *ch = &doc->chunks[c];
        int l0 = (c == c0) ? lf : 0;
        int l1 = (c == c1) ? last_line - ch->line_start : ch->nlines - 1;
        int s = -1, e = -1;
        double base;

        if (l1 < l0) continue;
        if (!retex_paragraph_get_line(ch->para, l0, &line))
            continue;
        base = y + (ch->y + line.y - y0);

        if (doc->sel_start != doc->sel_end &&
            ch->byte_end > ch->byte_start) {
            int lo = doc->sel_start < doc->sel_end
                         ? doc->sel_start : doc->sel_end;
            int hi = doc->sel_start < doc->sel_end
                         ? doc->sel_end : doc->sel_start;
            int cs = lo > ch->byte_start ? lo : ch->byte_start;
            int ce = hi < ch->byte_end ? hi : ch->byte_end;
            if (cs < ce) {
                s = cs - ch->byte_start;
                e = ce - ch->byte_start - 1;
            }
        }
        retex_paragraph_set_selection(ch->para, s, e);
        retex_paragraph_render_range(ch->para, be, l0, l1, x, base,
                                     colors, reverse_mode);
    }
}

double retex_doc_get_height(RetexDocument *doc)
{
    return doc ? doc->height : 0.0;
}

double retex_doc_get_width(RetexDocument *doc)
{
    return doc ? doc->width : 0.0;
}

int retex_doc_paragraph_count(RetexDocument *doc)
{
    return doc ? doc->npara : 0;
}

int retex_doc_paragraph_start(RetexDocument *doc, int index)
{
    if (!doc || index < 0 || index >= doc->npara)
        return 0;
    return doc->para_starts[index];
}

int retex_doc_reuse_count(RetexDocument *doc)
{
    return doc ? doc->reuse_count : 0;
}
