/*
 * m_legacy - historic v_* / se_* / escape_* API.
 *
 * Ported from the monolithic mls.c so XTCW keeps working while the core
 * library moves to the vs_* API.  Behaviour is intentionally the same as the
 * old implementation; new code should use m_var.h instead.
 */

#include "m_legacy.h"
#include "m_tool.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* ---- Variable system -------------------------------------------------- */

int v_init (void) { return m_create (100, sizeof (int)); }

void v_free (int vl)
{
	int p, *d;
	m_foreach (vl, p, d)
		m_free_strings (*d, 0);
	m_free (vl);
}

int v_set (int vs, const char *name, const char *value, int pos)
{
	int key = v_lookup (vs, name);
	v_kset (key, value, pos);
	return key;
}

void v_vaset (int vs, ...)
{
	va_list ap;
	char *name, *value;

	va_start (ap, vs);
	while ((name = va_arg (ap, char *)) != NULL) {
		value = va_arg (ap, char *);
		v_set (vs, name, value, VAR_APPEND);
	}
	va_end (ap);
}

void v_clr (int vs, const char *name) { v_kclr (v_lookup (vs, name)); }

char *v_get (int vs, const char *name, int pos)
{
	return v_kget (v_lookup (vs, name), pos);
}

int v_len (int vs, const char *name) { return v_klen (v_lookup (vs, name)); }

int v_find_key (int vs, const char *name)
{
	char *s;
	int p, *d;

	if (vs <= 0 || !name)
		return -1;
	m_foreach (vs, p, d)
	{
		s = STR (*d, 0);
		if (s && strcmp (s, name) == 0)
			return p;
	}
	return -1;
}

void v_remove (int vs, const char *name)
{
	int pos = v_find_key (vs, name);
	if (pos >= 0) {
		m_free_strings (INT (vs, pos), 0);
		m_del (vs, pos);
	}
}

int v_lookup (int vs, const char *name)
{
	if (is_empty (name))
		return -1;

	int p = v_find_key (vs, name);
	if (p >= 0)
		return INT (vs, p);

	TRACE (1, "Create on Stack (%d) Var: %s", vs, name);
	int var = m_create (2, sizeof (char *));
	char *s = strdup (name);
	m_put (var, &s);
	m_put (vs, &var);
	return var;
}

void v_kset (int var, const char *v, int row)
{
	char *val = NULL;
	if (v)
		val = strdup (v);

	if (row < 0 || row >= (int)m_len (var)) /* append */
	{
		m_put (var, &val);
	} else /* replace */
	{
		char **d = (char **)mls (var, row);
		if (*d)
			free (*d);
		*d = val;
	}
}

void v_kclr (int var)
{
	int i = 0;
	char **d;

	if (var <= 0)
		return;
	while (m_next (var, &i, &d))
		if (*d) {
			free (*d);
			*d = NULL;
		}
	m_setlen (var, 1);
}

char *v_kget (int var, int row)
{
	if (var <= 0)
		return "";
	int len = (int)m_len (var);
	if (row < 0 || row >= len)
		return "";
	char *s = STR (var, row);
	if (s == NULL)
		return "";
	return s;
}

int v_klen (int key)
{
	int len = key > 0 ? (int)m_len (key) - 1 : 0;
	return len > 0 ? len : 0;
}

/* ---- String expansion ------------------------------------------------- */

void se_init (str_exp_t *se) { memset (se, 0, sizeof *se); }

void se_free (str_exp_t *se)
{
	m_free_strings (se->splitbuf, 0);
	m_free (se->values);
	m_free (se->indices);
	m_free (se->buf);
	memset (se, 0, sizeof *se);
}

void se_realloc_buffers (str_exp_t *se)
{
	if (!se->buf) {
		se->splitbuf = m_create (10, sizeof (char *));
		se->values = m_create (10, sizeof (char *));
		se->indices = m_create (10, sizeof (int));
		se->buf = m_create (100, 1);
		return;
	}

	m_free_strings (se->splitbuf, 1);
	m_clear (se->values);
	m_clear (se->indices);
	m_clear (se->buf);
	se->max_row = 0;
}

static int legacy_parse_index (const char **s)
{
	int val;
	const char *p = *s;

	if (*p != '[')
		return 0;
	p++;
	if (*p == '*' && p[1] == ']') {
		*s = p + 2;
		return 1;
	}

	val = 0;
	while (isdigit ((unsigned char)*p)) {
		val *= 10;
		val += *p - '0';
		p++;
	}
	if (*p == ']') {
		*s = p + 1;
		return val + 2;
	}

	return 0;
}

void se_parse (str_exp_t *se, const char *frm)
{
	ASSERT (frm && se);

	se_realloc_buffers (se); /* alloc, or clear buffer */

	int b = se->splitbuf;
	char *cp, prev;
	const char *s, *s0;

	prev = 0;
	s = frm;
	s0 = s;

	for (;;) {
		if (*s == 0 || (*s == '$' && prev != '\\')) {
			/* prefix? */
			if (s0 != s) {
				cp = strndup (s0, (size_t)(s - s0));
				m_put (b, &cp);
			}
			if (*s == 0)
				break; /* exit */

			/* cut out varname */
			s0 = s; /* token start (with $-prefix) */
			s++;    /* skip leading $ */

			if (*s == '\'') {
				s++;
			} /* expand with single quotes */

			while (isalnum ((unsigned char)*s) || *s == '_')
				s++; /* until delimiter found */

			/* copy without delimiter */
			cp = strndup (s0, (size_t)(s - s0));
			m_put (b, &cp);
			m_put (se->values, &cp);

			int index = legacy_parse_index (&s);
			m_put (se->indices, &index);
			if (*s == 0)
				break; /* exit */

			s0 = s; /* s0 points to delimiter */
		}
		prev = *s;
		s++;
	}
}

static void legacy_repl_char (int buf, char ch)
{
	static const char tab[] = {'\\', '\0', '\n', '\r', '\'', '"', '\x1a'};
	static const char rep[] = {'\\', '0', 'n', 'r', '\'', '"', 'Z'};

	for (size_t i = 0; i < sizeof tab; i++)
		if (tab[i] == ch) {
			m_putc (buf, '\\');
			m_putc (buf, rep[i]);
			return;
		}
	m_putc (buf, ch);
}

void escape_buf (int buf, char *src)
{
	while (*src)
		legacy_repl_char (buf, *src++);
}

int escape_str (int buf, char *src)
{
	if (!buf)
		buf = m_create (100, 1);
	else
		m_clear (buf);
	escape_buf (buf, src);
	m_putc (buf, 0);
	return buf;
}

static int legacy_field_escape (int s2, char *s, int quotes)
{
	if (quotes)
		m_putc (s2, '\'');
	escape_buf (s2, s);
	if (quotes)
		m_putc (s2, '\'');
	return s2;
}

char *se_expand (str_exp_t *se, int vl, int row)
{
	int var, index;
	int p, vn;
	char **d, *s;
	int quotes = 0;

	m_clear (se->buf);
	int buf = se->buf;
	vn = 0; /* number of variables */

	m_foreach (se->splitbuf, p, d)
	{
		s = *d;

		if (*s != '$') { /* plain text part */
			m_write (buf, m_len (buf), s, strlen (s));
		} else { /* variable found */
			if (s[1] == '\'') {
				quotes = 1;
				s++;
			} else
				quotes = 0;
			var = v_lookup (vl, s + 1);
			index = INT (se->indices, vn);
			vn++;

			if (index == 1) { /* expand all values as a list */
				legacy_field_escape (buf, STR (var, 1), quotes);
				for (index = 2; index < (int)m_len (var);
				     index++) {
					m_putc (buf, ',');
					legacy_field_escape (buf,
							     STR (var, index),
							     quotes);
				}
			} else {
				if (index == 0)
					index = row; /* no index -> row */
				else
					index -= 2;

				if (index >= 0 && index < v_klen (var))
					legacy_field_escape (
					    buf, STR (var, index + 1), quotes);
			}
		}
	}

	m_putc (buf, 0);
	return mls (buf, 0);
}

char *se_string (int vl, const char *frm)
{
	str_exp_t se;
	int data;

	se_init (&se);
	se_parse (&se, frm);
	se_expand (&se, vl, 0);
	data = v_set (vl, "se_string", mls (se.buf, 0), 1);
	se_free (&se);
	return STR (data, 1);
}

/* ---- Comparisons / conversions --------------------------------------- */

int mstrcmp (int m, int p, const char *s)
{
	int res = 1;
	if (!s)
		return 1;
	while (p < (int)m_len (m)) {
		res = CHAR (m, p) - *s;
		if (res)
			break;
		if (*s == 0)
			return 0;
		p++;
		s++;
	}
	return res;
}

int mstr_to_long (int buf, int *p, long int *ret_val)
{
	int pp = 0;
	if (!p)
		p = &pp;
	if (buf <= 0 || *p < 0 || *p >= (int)m_len (buf))
		return -1;

	/* append zero but keep array length */
	if (CHAR (buf, m_len (buf) - 1) != 0) {
		m_putc (buf, 0);
		m_setlen (buf, m_len (buf) - 1);
	}

	errno = 0;
	char *endptr;
	char *start = mls (buf, *p);
	*ret_val = strtol (start, &endptr, 0);
	if (*endptr || errno)
		return -1;
	return 0;
}
