#ifndef M_LEGACY_H
#define M_LEGACY_H

/*
 * m_legacy - compatibility layer for the historic v_* / se_* / escape_* API.
 *
 * The functions in this module used to live in the monolithic mls.c.  They
 * are kept as a separate module so existing users (XTCW) can keep their call
 * sites while the core library moved to the vs_* / m_tool APIs.
 *
 * New code should prefer the vs_* API from m_var.h; this header is only for
 * source compatibility.
 */

#include "mls.h"

#include <stdarg.h>
#include <stdio.h>

/* Position argument for v_set/v_kset (historic names). */
enum { VAR_APPEND = -1, VAR_RENAME = 0, VAR_SET = 1 };

#define VAR_NAME(x) STR (x, 0)
#define v_create v_init

/* ---- Variable system (historic v_* API) ------------------------------- */

int v_init (void);
void v_free (int vs);

int v_set (int vs, const char *name, const char *value, int pos);
void v_vaset (int vs, ...);
void v_clr (int vs, const char *name);
char *v_get (int vs, const char *name, int pos);
int v_len (int vs, const char *name);
void v_remove (int vs, const char *name);
int v_lookup (int vs, const char *name);
int v_find_key (int vs, const char *name);

void v_kset (int key, const char *value, int pos);
void v_kclr (int key);
char *v_kget (int key, int pos);
int v_klen (int key);

/* ---- String expansion (historic se_* API) ----------------------------- */

typedef struct str_exp_st {
	int splitbuf;
	int max_row;
	int values;  /* [char*] */
	int indices; /* [int] */
	int buf;
} str_exp_t;

void se_init (str_exp_t *se);
void se_free (str_exp_t *se);
void se_realloc_buffers (str_exp_t *se);
void se_parse (str_exp_t *se, const char *frm);
char *se_expand (str_exp_t *se, int vl, int row);
char *se_string (int vl, const char *frm);

/* ---- Escaping / comparisons ------------------------------------------- */

/* mysql_escape_string compatible escaping into an mls buffer. */
int escape_str (int buf, char *src);
void escape_buf (int buf, char *src);

int mstrcmp (int m, int p, const char *s);
int mstr_to_long (int buf, int *p, long int *ret_val);

/* Historic "empty string" predicate. */
static inline int s_empty (int m)
{
	return !(m && m_len (m) && CHAR (m, 0));
}

#endif /* M_LEGACY_H */
