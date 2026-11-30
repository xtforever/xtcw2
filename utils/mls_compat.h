#ifndef MLS_COMPAT_H
#define MLS_COMPAT_H

/*
 * Source-compatibility shims for code written against the old monolithic
 * mls.h.  The real implementations live in the vendored upstream library
 * (including lib/m_legacy.c).
 *
 * Do not include this header from the implementation translation unit
 * (utils/mls.c): it includes mls_full.h directly.
 */

/* Historic arithmetic helpers from the old monolithic mls.h. */
#ifndef calc_percent
#define calc_percent(a, p) (((p) > 0) ? (a) * (p) / 100 : 0)
#endif
#ifndef increase_by_percent
#define increase_by_percent(a, p) calc_percent (a, (p) + 100)
#endif

/* Historic conststr_lookup_c() took only the C string and always copied it.
 * The new API has an explicit copy flag; keep the old one-argument call sites
 * working with the old copy semantics. */
#undef conststr_lookup_c
#define conststr_lookup_c(s) (conststr_lookup_c) ((s), 1)

/* The new s_cstr() is zero-copy.  XTCW historically passed transient C
 * strings, so keep the copying behaviour. */
#undef s_cstr
#define s_cstr(s) (conststr_lookup_c) ((s), 1)

#endif /* MLS_COMPAT_H */
