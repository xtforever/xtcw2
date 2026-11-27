CC = gcc
# Use prefix-based paths from the root makefile
CFLAGS += -Wall -I../utils -I../utils/utf8 -I../utils/utf32 -I$(incdir) -I$(incdir)/xtcw
LDFLAGS += -L$(libdir) -Wl,-rpath,$(libdir) -lxtcw -lretex -lnanosvg -lutils -lutf32 -lutf8 $(shell pkg-config --libs cairo cairo-xlib) -lXaw -lXmu -lXft -lfontconfig -lXrender -lXpm -lXext -lX11 -lXt -lm $(shell pkg-config --libs harfbuzz freetype2 fontconfig)

TESTS = test_utf8 test_utf32 test_distance test_ptable test_rtable test_markdown test_shaping test_hyphen test_tokenize_plain test_retex_unicode test_retex_plain test_retex_rich_lines test_retex_styled test_retex_doc test_wbravo test_wbravo_resize test_rich_wbravo test_wbravo_state test_wmarkdown test_wretex test_eqfader test_wspinbox test_wlistview test_wfilechooser test_wsplitter test_mls_foundation test_s_cstr test_wcl_compat test_trace test_mls_recursive test_m_table test_mls_ownership test_mls_stress test_mls_trace test_retex_layout test_retex_linebreak test_retex_math test_wlabel test_retex_hit test_wlabel_selection test_wlistmulti test_wlabel_multi_para test_wlabel_interactive test_selection_wlabel_v2 test_gridbox test_vbox test_wlabel_colors test_wlabel_comprehensive test_theme_parse test_wtoggleswitch test_wviewport test_wtabwidget test_wmenubutton test_wappwindow test_wmenubar test_waction test_wtoolbar test_wstatusbar test_wcombobox test_wcomboedit test_wlineedit_focus test_wprogressbar test_wcheckbox test_wformlayout test_wtooltip test_wdialog test_wtreeview test_wradiogroup test_mp3_chassis test_mp3_xftlabel test_mp3_widgets

GEOMETRY_TESTS = test_wlabel_geometry test_wlabel_multipara test_wedit_geometry test_hslider_geometry test_vslider_geometry test_canvas_geometry test_wlist4_geometry test_wpaned_geometry test_gridbox_layout test_vbox_layout test_hbox_layout

all: $(TESTS) $(GEOMETRY_TESTS)

# Relink tests when the toolkit libraries change; otherwise a stale test
# binary silently keeps using the previous libretex/libxtcw.
$(TESTS) $(GEOMETRY_TESTS): $(libdir)/libretex.so $(libdir)/libxtcw.so $(libdir)/libutils.so $(libdir)/libnanosvg.so $(libdir)/libutf8.so $(libdir)/libutf32.so

all: $(TESTS)

# test_markdown exercises the pure Markdown parser (no X11).
test_markdown: test_markdown.c ../wbuild_widgets/markdown.c
	$(CC) $(CFLAGS) -I../wbuild_widgets $^ -o $@ $(LDFLAGS)

# test_wmarkdown links the widget from libxtcw and inspects it via WmarkdownP.h.
test_wmarkdown: test_wmarkdown.c
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

# test_wbravo embeds the generated widget source (not yet part of libxtcw).
test_wbravo: test_wbravo.c ../build/source/Wbravo.c
	$(CC) $(CFLAGS) -I../build/include/xtcw test_wbravo.c ../build/source/Wbravo.c -o $@ $(LDFLAGS)

# test_wbravo_resize loads nb.txt (when present) and exercises resize/relayout.
test_wbravo_resize: test_wbravo_resize.c ../build/source/Wbravo.c
	$(CC) $(CFLAGS) -I../build/include/xtcw test_wbravo_resize.c ../build/source/Wbravo.c -o $@ $(LDFLAGS)

# test_rich_wbravo also embeds Wbravo.c and inspects the document via WbravoP.h.
test_rich_wbravo: test_rich_wbravo.c ../build/source/Wbravo.c
	$(CC) $(CFLAGS) -I../build/include/xtcw test_rich_wbravo.c ../build/source/Wbravo.c -o $@ $(LDFLAGS)

# test_wbravo_state embeds Wbravo.c and checks full-state save/load snapshots.
test_wbravo_state: test_wbravo_state.c ../build/source/Wbravo.c
	$(CC) $(CFLAGS) -I../build/include/xtcw test_wbravo_state.c ../build/source/Wbravo.c -o $@ $(LDFLAGS)

# bench_wbravo measures incremental edit cost on a large document.
bench_wbravo: bench_wbravo.c ../build/source/Wbravo.c
	$(CC) $(CFLAGS) -I../build/include/xtcw bench_wbravo.c ../build/source/Wbravo.c -o $@ $(LDFLAGS)

# bench_retex_layout measures chunked document layout on nb.txt (or a
# synthetic document) and reports time/heap/peak RSS/MLS handle high-water.
bench_retex_layout: bench_retex_layout.c
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

# test_mls_trace verifies the MLS_DEBUG trace/post-mortem code paths. The
# debug entry points always exist in libutils, so build the test itself with
# MLS_DEBUG even if the surrounding build is not.
test_mls_trace: test_mls_trace.c
	$(CC) $(CFLAGS) -DMLS_DEBUG $< -o $@ $(LDFLAGS)

%: %.c
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

run: all
	./run_all_tests.sh

clean:
	rm -f $(TESTS) $(GEOMETRY_TESTS) bench_wbravo bench_retex_layout *.o
