
#include "m_tool.h"
#include "mls.h"
#include "mls_internal.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#ifdef __GLIBC__
#include <printf.h>
#endif
#include <regex.h>
#include <search.h>
#include <stdarg.h>
#include <stdio.h>

/* Internal prototypes */
static int vas_app (int m, va_list ap);

/* Relocated Core Utilities */

/**
 * Executes a regular expression on a string and stores sub-matches in an
 * m-array.
 *
 * @param m The handle of the m-array to store matches. If <= 1, a new one is
 * allocated.
 * @param regex The regular expression pattern.
 * @param s The string to search.
 * @return The handle of the m-array containing the matches.
 */
int m_regex (int m, const char *regex, const char *s)
{
	char *szTemp;
	regex_t regc;
	regmatch_t *pm;
	int i, error;
	int subexp = 1;
	int p = 0;
	error = regcomp (&regc, regex, REG_EXTENDED);
	if (error)
		ERR ("REG_EXPRESSION %s not valid", regex);
	while (regex[p]) {
		if (regex[p] == '(')
			subexp++;
		p++;
	}
	pm = (regmatch_t *)malloc (sizeof (regmatch_t) * subexp);
	if (m > 1)
		m_free_strings (m, 1);
	else
		m = m_alloc (subexp + 1, sizeof (char *), MFREE_STR);
	error = regexec (&regc, s, subexp, pm, 0);
	if (!error) {
		for (i = 0; i < subexp; i++) {
			if (pm[i].rm_so == -1)
				break;
			szTemp = strndup (s + pm[i].rm_so,
					  pm[i].rm_eo - pm[i].rm_so);
			m_put (m, &szTemp);
		}
	}
	free (pm);
	regfree (&regc);
	return m;
}

/**
 * Sorts an m-array using qsort.
 *
 * @param list The handle of the m-array to sort.
 * @param compar Comparison function pointer.
 */
void m_qsort (int list, int (*compar) (const void *, const void *))
{
	qsort (m_buf (list), m_len (list), m_width (list), compar);
}

/**
 * qsort comparator for an m-array of char* strings (MFREE_STR).
 * Use with m_qsort(list, cmp_mstr): compares the pointed-to strings, so the
 * list ends up in strcmp order.
 */
int cmp_mstr (const void *a, const void *b)
{
	return strcmp (*(char *const *)a, *(char *const *)b);
}

/**
 * Performs a linear search on an m-array.
 *
 * @param key Pointer to the element to search for.
 * @param list The handle of the m-array.
 * @param compar Comparison function pointer.
 * @return The index of the element if found, or -1.
 */
int m_lfind (const void *key, int list,
	     int (*compar) (const void *, const void *))
{
	size_t max;
	if (list < 1 || m_len (list) == 0)
		return -1;
	max = m_len (list);
	void *res = lfind (key, m_buf (list), &max, m_width (list), compar);
	if (res)
		return (res - m_buf (list)) / m_width (list);
	return -1;
}

/**
 * Reads all available data from a file descriptor into an m-array.
 *
 * @param fd The file descriptor to read from.
 * @param buffer The handle of the m-array to store the data.
 * @return The number of bytes read, or a negative value on error.
 */
int ioread_all (int fd, int buffer)
{
	ssize_t total = 0;
	ssize_t n = 0;
	m_clear (buffer);
	do {
		total += n;
		m_setlen (buffer, total + 4096);
		n = read (fd, mls (buffer, total), 4096);
		if (n < 0) {
			if (errno == EINTR) {
				n = 0;
				continue;
			}
			break;
		}
	} while (n > 0);
	m_setlen (buffer, total);
	m_putc (buffer, 0);
	return n;
}

/* String Utilities */

/**
 * Allocates a new string buffer.
 *
 * @return The handle of the new string buffer.
 */
int s_new (void) { return m_alloc (16, 1, MFREE); }

/**
 * Frees a string buffer.
 *
 * @param h The handle of the string buffer to free.
 */
void s_free (int h) { m_free (h); }

/**
 * Calculates the length of a string stored in an m-array.
 *
 * @param m The handle of the string buffer.
 * @return The length of the string, excluding the null terminator.
 */
int s_strlen (int m)
{
	if (m <= 0)
		return 0;
	int len = m_len (m);
	while (len > 0 && CHAR (m, len - 1) == 0)
		len--;
	return len;
}

/**
 * Appends a C-style string to an existing string buffer.
 *
 * @param m The handle of the string buffer.
 * @param s The C-style string to append.
 * @return The handle of the string buffer.
 */
int s_app1 (int m, char *s)
{
	int p = s_strlen (m);
	m_write (m, p, s, strlen (s) + 1);
	return m;
}

/**
 * Internal helper to append multiple strings from a va_list.
 */
static int vas_app (int m, va_list ap)
{
	char *name;
	while ((name = va_arg (ap, char *)) != NULL) {
		s_app1 (m, name);
	}
	return m;
}

/**
 * Appends one or more C-style strings to a string buffer.
 *
 * @param m The handle of the string buffer. If <= 0, a new one is allocated.
 * @param ... Variable list of C-style strings, terminated by NULL.
 * @return The handle of the string buffer.
 */
int s_app (int m, ...)
{
	va_list ap;
	if (m <= 0)
		m = s_new ();
	va_start (ap, m);
	vas_app (m, ap);
	va_end (ap);
	return m;
}

/**
 * Formatted append to a string buffer using a va_list.
 *
 * @param m The handle of the string buffer. If <= 0, a new one is allocated.
 * @param p The position to start writing. If < 0 or > length, it appends.
 * @param format The format string.
 * @param ap The va_list of arguments.
 * @return The handle of the string buffer.
 */
int vas_printf (int m, int p, const char *format, va_list ap)
{
	int len;
	va_list copy1;
	va_copy (copy1, ap);
	len = vsnprintf (0, 0, format, copy1);
	va_end (copy1);
	len++;

	// create a buffer
	if (m <= 0) {
		m = m_alloc (len, 1, MFREE);
		p = 0;
	} else { // re-use buffer and resize
		if (p < 0 || p > m_len (m)) {
			p = s_strlen (m);
		}
	}
	m_setlen (m, (size_t)len + p);
	// buffer has correct size, now put our string at offset p
	vsnprintf (mls (m, p), (size_t)len, format, ap);
	return m;
}

/**
 * Formatted append to a string buffer.
 *
 * @param m The handle of the string buffer.
 * @param p The position to start writing.
 * @param format The format string.
 * @param ... Variable list of arguments.
 * @return The handle of the string buffer.
 */
int s_printf (int m, int p, char *format, ...)
{
	va_list ap;
	va_start (ap, format);
	m = vas_printf (m, p, format, ap);
	va_end (ap);
	return m;
}

/**
 * Creates a new string buffer from a C-style string.
 *
 * @param s The C-style string to copy.
 * @return The handle of the new string buffer.
 */
int s_dup (const char *s)
{
	if (s == NULL || *s == 0)
		return s_new ();
	int h = s_new ();
	s_app1 (h, (char *)s);
	return h;
}

/**
 * Clones a string buffer.
 *
 * @param h The handle of the string buffer to clone.
 * @return A new handle to the cloned string buffer.
 */
int s_clone (int h)
{
	if (h <= 0)
		return 0;
	int ret = m_dub (h);
	if (m_len (ret) == 0 || CHAR (ret, m_len (ret) - 1) != 0)
		m_putc (ret, 0);
	return ret;
}

/**
 * Copies a string buffer into a new string buffer.
 *
 * @param h The handle of the string buffer to copy.
 * @return The handle of the new string buffer.
 */
int s_mdup (int h) { return s_clone (h); }

/**
 * Resizes a string buffer and ensures it is null-terminated.
 *
 * @param h The handle of the string buffer.
 * @param len The new length.
 * @return The handle of the string buffer.
 */
int s_resize (int h, int len)
{
	if (h == 0 || len < 0)
		return h;
	m_setlen (h, len + 1);
	CHAR (h, len) = 0;
	return h;
}

/**
 * Clears the content of a string buffer.
 *
 * @param h The handle of the string buffer.
 */
void s_clear (int h) { m_clear (h); }

/**
 * Checks if a string buffer starts with a given prefix.
 *
 * @param h The handle of the string buffer.
 * @param prefix The prefix to check.
 * @return 1 if it has the prefix, 0 otherwise.
 */
int s_has_prefix (int h, const char *prefix)
{
	if (h == 0 || prefix == NULL)
		return 0;
	int pre_len = strlen (prefix);
	int h_len = s_strlen (h);
	if (pre_len > h_len)
		return 0;
	return strncmp (m_str (h), prefix, pre_len) == 0;
}

/**
 * Checks if a string buffer ends with a given suffix.
 *
 * @param h The handle of the string buffer.
 * @param suffix The suffix to check.
 * @return 1 if it has the suffix, 0 otherwise.
 */
int s_has_suffix (int h, const char *suffix)
{
	if (h <= 0 || suffix == NULL)
		return 0;
	int suf_len = strlen (suffix);
	int h_len = s_strlen (h);
	if (suf_len > h_len)
		return 0;
	return memcmp ((char *)m_buf (h) + h_len - suf_len, suffix, suf_len) ==
	       0;
}

/**
 * Creates a string buffer from a long value.
 *
 * @param val The long value.
 * @return The handle of the new string buffer.
 */
int s_from_long (long val)
{
	int h = s_new ();
	s_printf (h, 0, "%ld", val);
	return h;
}

/**
 * Calculates a hash value for a string buffer (djb2 algorithm).
 *
 * @param h The handle of the string buffer.
 * @return The 32-bit hash value.
 */
uint32_t s_hash (int h)
{
	const char *s = m_str (h);
	uint32_t hash = 5381;
	int c;
	while ((c = *s++))
		hash = ((hash << 5) + hash) + c;
	return hash;
}

/**
 * Joins multiple C-style strings with a separator into a new string buffer.
 *
 * @param sep The separator string.
 * @param ... Variable list of C-style strings, terminated by NULL.
 * @return The handle of the new string buffer.
 */
int s_join (const char *sep, ...)
{
	int h = s_new ();
	va_list ap;
	char *s;
	int first = 1;

	va_start (ap, sep);
	while ((s = va_arg (ap, char *)) != NULL) {
		if (!first && sep && *sep)
			s_app1 (h, (char *)sep);
		first = 0;
		s_app1 (h, s);
	}
	va_end (ap);
	return h;
}

/**
 * Compares two string buffers lexicographically.
 *
 * @param a Handle of the first string buffer.
 * @param b Handle of the second string buffer.
 * @return 0 if equal, <0 if a < b, >0 if a > b.
 */
int s_cmp (int a, int b) { return s_subcmp (a, 0, -1, b, 0, -1); }

/**
 * Compares up to n characters of two string buffers.
 *
 * @param a Handle of the first string buffer.
 * @param b Handle of the second string buffer.
 * @param n Maximum number of characters to compare.
 * @return 0 if equal, <0 if a < b, >0 if a > b.
 */
int s_ncmp (int a, int b, int n) { return s_subcmp (a, 0, n - 1, b, 0, n - 1); }

/**
 * Finds the first occurrence of a character in a string buffer.
 *
 * @param h The handle of the string buffer.
 * @param c The character to find.
 * @param off The offset to start searching from.
 * @return The index of the character, or -1.
 */
int s_chr (int h, int c, int off)
{
	if (h <= 0 || off < 0)
		return -1;
	int len = s_strlen (h);
	if (off >= len)
		return -1;
	void *p = memchr ((char *)m_buf (h) + off, c, len - off);
	if (p == NULL)
		return -1;
	return (char *)p - (char *)m_buf (h);
}

/**
 * Finds the last occurrence of a character in a string buffer.
 *
 * @param h The handle of the string buffer.
 * @param c The character to find.
 * @return The index of the character, or -1.
 */
int s_rchr (int h, int c)
{
	if (h == 0)
		return -1;
	const char *s = m_str (h);
	int len = s_strlen (h);
	for (int i = len - 1; i >= 0; i--) {
		if (s[i] == c)
			return i;
	}
	return -1;
}

/**
 * Finds the first occurrence of a substring in a string buffer.
 *
 * @param h The handle of the string buffer.
 * @param sub The substring to find.
 * @return The index of the substring, or -1.
 */
int s_find (int h, const char *sub)
{
	if (h <= 0 || sub == NULL || *sub == 0)
		return -1;
	int h_len = s_strlen (h);
	int sub_len = strlen (sub);
	void *p = memmem (m_buf (h), h_len, sub, sub_len);
	if (p == NULL)
		return -1;
	return (char *)p - (char *)m_buf (h);
}

/**
 * Calculates the length of the initial segment of a string buffer which
 * consists entirely of characters in accept.
 *
 * @param h The handle of the string buffer.
 * @param accept C-style string containing characters to accept.
 * @return The number of characters in the initial segment.
 */
int s_spn (int h, const char *accept)
{
	if (h <= 0 || accept == NULL)
		return 0;
	const char *s = (char *)m_buf (h);
	int len = s_strlen (h);
	int i;
	for (i = 0; i < len; i++) {
		if (strchr (accept, s[i]) == NULL)
			break;
	}
	return i;
}

/**
 * Calculates the length of the initial segment of a string buffer which
 * consists entirely of characters not in reject.
 *
 * @param h The handle of the string buffer.
 * @param reject C-style string containing characters to reject.
 * @return The number of characters in the initial segment.
 */
int s_cspn (int h, const char *reject)
{
	if (h <= 0 || reject == NULL)
		return 0;
	const char *s = (char *)m_buf (h);
	int len = s_strlen (h);
	int i;
	for (i = 0; i < len; i++) {
		if (strchr (reject, s[i]) != NULL)
			break;
	}
	return i;
}

/**
 * Concatenates a C-style string to a string buffer.
 *
 * @param h The handle of the string buffer. If <= 0, a new one is allocated.
 * @param src The C-style string to concatenate.
 * @return The handle of the string buffer.
 */
int s_cat (int h, const char *src)
{
	if (h == 0)
		h = s_new ();
	if (src)
		s_app1 (h, (char *)src);
	return h;
}

/**
 * Concatenates the content of a string buffer to a string buffer.
 *
 * @param h The handle of the string buffer. If <= 0, a new one is allocated.
 * @param src The handle of the string buffer to concatenate.
 * @return The handle of the string buffer.
 */
int s_mcat (int h, int src)
{
	if (h == 0)
		h = s_new ();
	if (src > 0 && s_strlen (src) > 0)
		m_write (h, s_strlen (h), m_str (src), s_strlen (src) + 1);
	return h;
}

/**
 * Concatenates up to n characters of a C-style string to a string buffer.
 *
 * @param h The handle of the string buffer. If <= 0, a new one is allocated.
 * @param src The C-style string to concatenate.
 * @param n Maximum number of characters to concatenate.
 * @return The handle of the string buffer.
 */
int s_ncat (int h, const char *src, int n)
{
	if (h == 0)
		h = s_new ();
	if (src && n > 0) {
		size_t src_len = strlen (src);
		int len = n < (int)src_len ? n : (int)src_len;
		m_write (h, s_strlen (h), src, len);
		m_putc (h, 0);
	}
	return h;
}

/**TODO!
 * Extracts a substring into a new string buffer.
 *
 * @param h The handle of the source string buffer.
 * @param pos Starting position.
 * @param len Length of the substring.
 * @return The handle of the new string buffer.
 */
int s_sub (int h, int pos, int len)
{
	return s_slice (0, 0, h, pos, pos + len - 1);
}

/**
 * Returns the leftmost n characters of a string buffer as a new string buffer.
 *
 * @param h The handle of the string buffer.
 * @param n Number of characters to return.
 * @return The handle of the new string buffer.
 */
int s_left (int h, int n) { return s_sub (h, 0, n); }

/**
 * Returns the rightmost n characters of a string buffer as a new string buffer.
 *
 * @param h The handle of the string buffer.
 * @param n Number of characters to return.
 * @return The handle of the new string buffer.
 */
int s_right (int h, int n)
{
	if (h <= 0 || n <= 0)
		return s_new ();
	int h_len = s_strlen (h);
	if (n >= h_len)
		return s_clone (h);
	return s_slice (0, 0, h, h_len - n, h_len - 1);
}

/**
 * Replaces all occurrences of a substring with another string.
 *
 * @param h The handle of the string buffer.
 * @param old Substring to find.
 * @param replacement String to replace with.
 * @return A new handle to the string buffer with replacements.
 */
int s_replace_c (int h, const char *old, const char *replacement)
{
	if (h == 0 || old == NULL || *old == 0)
		return s_clone (h);
	if (replacement == NULL)
		replacement = "";

	int new_h = s_new ();
	const char *s = m_str (h);
	const char *start = s;
	const char *p;
	int old_len = strlen (old);

	while ((p = strstr (start, old)) != NULL) {
		if (p > start)
			s_ncat (new_h, start, p - start);
		s_cat (new_h, replacement);
		start = p + old_len;
	}
	s_cat (new_h, start);
	return new_h;
}

/**TODO!
 * Trims specified characters from both ends of a string buffer.
 *
 * @param h The handle of the string buffer.
 * @param chars C-style string containing characters to trim. If NULL,
 * whitespace is trimmed.
 * @return A new handle to the trimmed string buffer.
 */
int s_trim_c (int h, const char *chars)
{
	if (h == 0)
		return s_new ();
	if (is_empty (chars))
		chars = " \t\n\r";

	const char *s = m_str (h);
	int len = s_strlen (h);
	int start = 0;
	int end = len - 1;

	while (start <= end && strchr (chars, s[start]))
		start++;
	while (end >= start && strchr (chars, s[end]))
		end--;

	return s_slice (0, 0, h, start, end - start + 1);
}

/**
 * Returns the last non-null character of a string buffer.
 *
 * @param m The handle of the string buffer.
 * @return The last character, or 0 if empty.
 */
int s_lastchar (int m)
{
	int len = m_len (m);
	if (len == 0)
		return 0;
	do {
		len--;
	} while (len > 0 && CHAR (m, len) == 0);
	return CHAR (m, len);
}

/**
 * Copies a range of characters from one string buffer to a new one.
 *
 * @param m The source handle.
 * @param first_char Index of the first character.
 * @param last_char Index of the last character. If negative, goes to the end.
 * @return The handle of the new string buffer.
 */
int s_copy (int m, int first_char, int last_char)
{
	return s_slice (0, 0, m, first_char, last_char);
}

/**
 * Finds the index of a character in an m-array buffer.
 *
 * @param buf The handle of the buffer.
 * @param p Starting index.
 * @param ch Character to find.
 * @return The index, or -1.
 */
int s_index (int buf, int p, int ch)
{
	unsigned char *d;
	while (p < m_len (buf)) {
		d = mls (buf, p);
		if (*d == ch)
			return p;
		p++;
	}
	return -1;
}

/**
 * Splits a string into an m-array of strings based on a delimiter character.
 *
 * @param m The handle to store the resulting strings. If 0, a new one is
 * allocated.
 * @param s The string to split.
 * @param c The delimiter character.
 * @param remove_wspace If non-zero, trims whitespace from the parts.
 * @return The handle of the m-array of strings.
 */
int s_split (int m, const char *s, int c, int remove_wspace)
{
	int p = 0, start = 0, end;
	char *szTemp;

	if (m)
		m_free_strings (m, 1);
	else
		m = m_alloc (10, sizeof (char *), MFREE_STR);

	for (;;) {
		if (remove_wspace)
			while (isspace (s[p]) && s[p] != c)
				p++;
		start = p;
		while (s[p] && s[p] != c)
			p++;
		if (remove_wspace) {
			end = p;
			while (end > start && isspace (s[--end]))
				;
			if (end >= start && !isspace (s[end])) {
				szTemp = strndup (s + start, end - start + 1);
			} else
				szTemp = strdup ("");
		} else {
			end = p;
			if (end > start) {
				szTemp = strndup (s + start, end - start);
			} else
				szTemp = strdup ("");
		}
		m_put (m, &szTemp);
		if (s[p])
			p++;
		else
			break;
	}
	return m;
}

/**
 * Creates a slice of a string buffer.
 *
 * @param dest Destination handle. If 0, a new one is allocated.
 * @param offs Destination offset.
 * @param m Source handle.
 * @param a Start index.
 * @param b End index.
 * @return The handle of the resulting string buffer.
 */
int s_slice (int dest, int offs, int m, int a, int b)
{
	int ret = m_slice (dest, offs, m, a, b);
	if (ret <= 0)
		ret = s_new ();
	if (m_len (ret) == 0 || CHAR (ret, m_len (ret) - 1) != 0)
		m_putc (ret, 0);
	return ret;
}

/**
 * Finds a pattern in a string buffer.
 *
 * @param m The handle of the string buffer.
 * @param offs Starting offset.
 * @param pattern The handle of the pattern string.
 * @return The index, or -1.
 */
int s_strstr (int m, int offs, int pattern)
{
	if (m <= 0 || pattern <= 0)
		return -1;
	int m_len_val = s_strlen (m);
	if (offs < 0 || offs >= m_len_val)
		return -1;
	int p_len = s_strlen (pattern);
	if (p_len == 0)
		return offs;

	void *res = memmem (m_buf (m) + offs, m_len_val - offs, m_buf (pattern),
			    p_len);
	if (res)
		return (char *)res - (char *)m_buf (m);
	return -1;
}

/**
 * Replaces occurrences of a pattern in a string buffer.
 *
 * @param dest Destination handle. If 0, a new one is allocated.
 * @param src Source handle.
 * @param pattern Handle of the pattern to find.
 * @param replace Handle of the replacement string.
 * @param count Maximum number of replacements.
 * @return The handle of the destination string buffer.
 */
int s_replace (int dest, int src, int pattern, int replace, int count)
{
	if (dest == 0)
		dest = s_new ();
	else
		m_clear (dest);
	ASSERT (m_width (dest) == 1);
	if (s_isempty (src) || s_isempty (pattern))
		return dest;
	int offs = 0;
	int replace_last = s_strlen (replace) - 1;
	int pattern_len = s_strlen (pattern);
	for (;;) {
		int pos = s_strstr (src, offs, pattern);
		if (pos < 0)
			break;
		m_slice (dest, m_len (dest), src, offs, pos - 1);
		m_slice (dest, m_len (dest), replace, 0, replace_last);
		offs = pos + pattern_len;
		if (--count == 0)
			break;
	}
	m_slice (dest, m_len (dest), src, offs, -1);
	if (m_len (dest) == 0 || CHAR (dest, m_len (dest) - 1) != 0)
		m_putc (dest, 0);
	return dest;
}

/**
 * Compares a substring of a string buffer with a pattern.
 *
 * @param m Source handle.
 * @param offs Source offset.
 * @param pattern Pattern handle.
 * @param n Number of characters to compare.
 * @return 0 if equal, otherwise like strncmp.
 */
int s_strncmp (int m, int offs, int pattern, int n)
{
	return s_subcmp (m, offs, offs + n - 1, pattern, 0, n - 1);
}

/**
 * Compares two substrings of m-arrays.
 *
 * @param s0 First m-array handle.
 * @param s0a Start index of first substring.
 * @param s0b End index of first substring.
 * @param s1 Second m-array handle.
 * @param s1a Start index of second substring.
 * @param s1b End index of second substring.
 * @return 0 if equal, <0 if s0 < s1, >0 if s0 > s1.
 */
int s_subcmp (int s0, int s0a, int s0b, int s1, int s1a, int s1b)
{
	if (s0 <= 0 && s1 <= 0)
		return 0;
	if (s0 <= 0)
		return -1;
	if (s1 <= 0)
		return 1;

	int len0 = s_strlen (s0);
	int len1 = s_strlen (s1);

	// Normalize indices like m_slice
	if (s0b < 0)
		s0b += len0;
	if (s0a < 0)
		s0a += len0;
	if (s1b < 0)
		s1b += len1;
	if (s1a < 0)
		s1a += len1;

	// Clamp bounds
	if (s0a < 0)
		s0a = 0;
	if (s0b >= len0)
		s0b = len0 - 1;
	if (s1a < 0)
		s1a = 0;
	if (s1b >= len1)
		s1b = len1 - 1;

	int sub_len0 = (s0b >= s0a) ? (s0b - s0a + 1) : 0;
	int sub_len1 = (s1b >= s1a) ? (s1b - s1a + 1) : 0;

	int min_len = (sub_len0 < sub_len1) ? sub_len0 : sub_len1;
	int res = 0;
	if (min_len > 0) {
		res = memcmp ((char *)m_buf (s0) + s0a,
			      (char *)m_buf (s1) + s1a, min_len);
	}

	if (res != 0)
		return res;
	return sub_len0 - sub_len1;
}

/**
 * Checks if a string buffer is empty.
 *
 * @param m The handle of the string buffer.
 * @return 1 if empty, 0 otherwise.
 */
int s_isempty (int m)
{
	if (m <= 0 || m_len (m) == 0)
		return 1;
	return (CHAR (m, 0) == 0);
}

/**TODO!
 * Trims whitespace from both ends of a string buffer (in-place).
 *
 * @param m The handle of the string buffer.
 * @return The handle of the string buffer.
 */
int s_trim (int m)
{
	int p = 0;
	if (s_isempty (m))
		return m;
	while (p < m_len (m) && isspace (CHAR (m, p)))
		p++;
	if (p > 0)
		m_remove (m, 0, p);
	p = m_len (m) - 1;
	while (p >= 0 && (CHAR (m, p) == 0 || isspace (CHAR (m, p))))
		p--;
	m_setlen (m, p + 1);
	m_putc (m, 0);
	return m;
}

/**
 * Converts a string buffer to lowercase (in-place).
 *
 * @param m The handle of the string buffer.
 * @return The handle of the string buffer.
 */
int s_lower (int m)
{
	if (s_isempty (m))
		return m;
	int p;
	char *d;
	m_foreach (m, p, d) *d = tolower (*d);
	return m;
}

/**
 * Converts a string buffer to uppercase (in-place).
 *
 * @param m The handle of the string buffer.
 * @return The handle of the string buffer.
 */
int s_upper (int m)
{
	if (s_isempty (m))
		return m;
	int p;
	char *d;
	m_foreach (m, p, d) *d = toupper (*d);
	return m;
}

/**
 * Splits a string buffer into an m-array of string handles.
 *
 * @param dest Handle of the resulting m-array. If 0, a new one is allocated.
 * @param src Handle of the source string buffer.
 * @param pattern Handle of the delimiter string buffer.
 * @return The handle of the resulting m-array.
 */
int s_msplit (int dest, int src, int pattern)
{
	if (dest == 0)
		dest = m_alloc (10, sizeof (int), MFREE_EACH);
	else
		m_clear (dest);
	int offs = 0;
	int plen = s_strlen (pattern);
	for (;;) {
		int pos = s_strstr (src, offs, pattern);
		if (pos < 0)
			break;
		m_puti (dest, s_slice (0, 0, src, offs, pos - 1));
		offs = pos + plen;
	}
	m_puti (dest, s_slice (0, 0, src, offs, -1));
	return dest;
}

/**
 * Like s_msplit, but optionally trims whitespace from each token in place
 * (s_trim) before returning. The destination array is MFREE_EACH: m_free
 * it once to release all token handles.
 *
 * @param dest Destination handle. If 0, a new one is allocated.
 * @param src The source string buffer.
 * @param pattern The pattern string buffer.
 * @param trim If non-zero, s_trim is applied to each token.
 * @return The handle of the destination array.
 */
int s_msplit_trim (int dest, int src, int pattern, int trim)
{
	dest = s_msplit (dest, src, pattern);
	if (trim) {
		int p;
		int *d;
		m_foreach (dest, p, d) s_trim (*d);
	}
	return dest;
}

/**
 * Joins an m-array of string handles into a single string buffer.
 *
 * @param dest Destination handle. If 0, a new one is allocated.
 * @param srcs Handle of the m-array of string handles.
 * @param seperator Handle of the separator string buffer.
 * @return The handle of the destination string buffer.
 */
int s_implode (int dest, int srcs, int seperator)
{
	return s_implode_q (dest, srcs, seperator, 0);
}

/**
 * Like s_implode(), but optionally quotes every element. With quote == '\''
 * or '"' each element is wrapped in that character and any occurrence of it
 * inside the element is doubled, so the result stays well formed for SQL/CSV
 * (e.g. 'O''Brien'). quote == 0 joins without quoting, exactly like
 * s_implode(); an empty/NULL separator just concatenates the elements.
 *
 * @param dest Destination handle. If 0, a new one is allocated.
 * @param srcs Handle of the m-array of string handles.
 * @param seperator Handle of the separator string buffer.
 * @param quote Quote character: 0 for none, or '\'' / '"'.
 * @return The handle of the destination string buffer.
 */
int s_implode_q (int dest, int srcs, int seperator, char quote)
{
	if (dest == 0)
		dest = s_new ();
	else
		m_clear (dest);
	if (srcs <= 0 || m_len (srcs) == 0)
		goto leave;

	int p, *d;
	m_foreach (srcs, p, d)
	{
		if (p)
			m_slice (dest, m_len (dest), seperator, 0, -2);
		if (!quote) {
			m_slice (dest, m_len (dest), *d, 0, -2);
			continue;
		}
		m_putc (dest, quote);
		for (char *s = m_str (*d); *s; s++) {
			m_putc (dest, *s);
			if (*s == quote)
				m_putc (dest, quote);
		}
		m_putc (dest, quote);
	}
leave:
	m_putc (dest, 0);
	return dest;
}

/**
 * Duplicates a C-style string into a new string buffer.
 *
 * @param s The C-style string.
 * @return The handle of the new string buffer.
 */
int s_strdup_c (const char *s) { return s_dup (s); }

/**
 * Copies a C-style string into an existing string buffer.
 *
 * @param out Handle of the destination string buffer. If <= 0, a new one is
 * allocated.
 * @param s The C-style string.
 * @return The handle of the string buffer.
 */
int s_strcpy_c (int out, const char *s)
{
	if (out <= 0)
		out = s_new ();
	m_clear (out);
	s_app1 (out, (char *)s);
	return out;
}

/**
 * Copies a MLS-style string into an string buffer.
 *
 * @param out Handle of the destination string buffer. If <= 0, a new one is
 * allocated.
 * @param s The MLS-style string.
 * @return The handle of the string buffer.
 */
int s_strcpy (int out, int in) { return s_slice (out, 0, in, 0, -1); }

/**
 * Prints a string buffer followed by a newline.
 *
 * @param m The handle of the string buffer.
 */
void s_puts (int m) { printf ("%s\n", m_str (m)); }

/** TODO!
 * print up to n charcaters of string
 *
 * @param m The handle of the string buffer.
 * @param n The length
 */
void s_write (int m, int n)
{
	int p;
	char *d;
	m_foreach (m, p, d)
	{
		if (!*d)
			break;
		fputc (*d, stdout);
	}
}

/* Custom printf support (glibc only: musl has no printf.h and nothing
   in rootinfo uses the %M specifier) */
#ifdef __GLIBC__

/**
 * Internal handler for the %M specifier in printf.
 * Expects an m-array string handle.
 */
static int mls_printf_handler (FILE *stream, const struct printf_info *info,
			       const void *const *args)
{
	const int p = *((const int *)args[0]);
	return fprintf (stream, "%s", m_str (p));
}

/**
 * Internal arginfo handler for the %M specifier in printf.
 */
static int mls_printf_arginfo (const struct printf_info *info, size_t n,
			       int *argtypes, int *size)
{
	if (n > 0) {
		argtypes[0] = PA_INT;
	}
	return 1;
}

/**
 * Registers the %M specifier for printf to handle m-array string handles.
 */
void m_register_printf ()
{
	if (register_printf_specifier ('M', mls_printf_handler,
				       mls_printf_arginfo) != 0) {
		ERR ("Failed to register printf specifier 'M'\n");
	}
}

#endif /* __GLIBC__ */

/* Other Utilities */

/**
 * Reads the entire content of a file into a new string buffer.
 *
 * @param filename Path to the file.
 * @return The handle of the new string buffer, or -1 on error.
 */
int m_str_from_file (char *filename)
{
	int m = m_alloc (100, 1, MFREE);
	int fd = open (filename, O_RDONLY);
	if (fd < 0) {
		m_free (m);
		return -1;
	}
	ioread_all (fd, m);
	close (fd);
	return m;
}

/**
 * Writes an m-array of char* strings (MFREE_STR, e.g. from s_split()) to a
 * text file, one element per line. NULL elements are skipped. This is the
 * inverse of m_strlist_load() for the common "one name per line" file.
 *
 * ponytail: a '\n' or '\r' inside an element cannot be represented (it would
 * read back as extra lines); upgrade path is escaping or length-prefixing.
 * The file is truncated in place, so a crash mid-write loses the old content;
 * upgrade path is write-temp-then-rename.
 *
 * @param list Handle of the m-array of char* strings.
 * @param path Output file path.
 * @return 0 on success, -1 if the file cannot be opened or closed.
 */
int m_strlist_save (int list, const char *path)
{
	if (list <= 0 || !path)
		return -1;
	FILE *fp = fopen (path, "w");
	if (!fp)
		return -1;
	int i;
	char **sp;
	m_foreach (list, i, sp)
	{
		if (*sp)
			fprintf (fp, "%s\n", *sp);
	}
	return fclose (fp) == 0 ? 0 : -1;
}

/**
 * Reads a text file into a fresh m-array of char* strings (MFREE_STR), one
 * element per line. A trailing carriage return is stripped, so CRLF files
 * load cleanly. The round-trip with m_strlist_save() is symmetric for any
 * element without a '\n' or '\r'. An empty file yields an empty (but valid)
 * list.
 *
 * @param path Input file path.
 * @return Handle of the new string list, or -1 if the file cannot be opened.
 */
int m_strlist_load (const char *path)
{
	if (!path)
		return -1;
	FILE *fp = fopen (path, "r");
	if (!fp)
		return -1;

	int list = m_alloc (16, sizeof (char *), MFREE_STR);
	int line = s_new ();
	while (s_readln (line, fp) != EOF) {
		char *p = m_str (line);
		p[strcspn (p, "\r\n")] = 0;
		char *s = strdup (p); /* NULL only on OOM; save skips it */
		m_put (list, &s);
	}
	s_free (line);
	fclose (fp);
	return list;
}

/**
 * Lists the entries of a directory into a fresh m-array of char* strings
 * (MFREE_STR), like os.listdir(). "." and ".." are skipped; the order is the
 * filesystem readdir() order. This is the directory counterpart of
 * m_str_from_file().
 *
 * @param path Directory path.
 * @return Handle of the new string list, or -1 if the directory cannot be
 * opened.
 */
int m_dir_list (const char *path)
{
	if (!path)
		return -1;
	DIR *d = opendir (path);
	if (!d)
		return -1;

	int list = m_alloc (16, sizeof (char *), MFREE_STR);
	struct dirent *e;
	while ((e = readdir (d)) != NULL) {
		if (strcmp (e->d_name, ".") == 0 ||
		    strcmp (e->d_name, "..") == 0)
			continue;
		char *s = strdup (e->d_name); /* NULL only on OOM */
		m_put (list, &s);
	}
	closedir (d);
	return list;
}

/**
 * Internal helper to skip a delimiter string.
 */
static void skip_delim (char **s, char *delim)
{
	while (**s && *delim && **s == *delim) {
		(*s)++;
		delim++;
	}
}

/**
 * Internal helper to skip characters until a delimiter string is found.
 */
static void skip_unitl_delim (char **s, char *delim)
{
	char *p = strstr (*s, delim);
	if (p) {
		*s = p;
		return;
	}
	while (**s)
		(*s)++;
}

/**
 * Internal helper to cut a word from a string based on a delimiter.
 */
static int cut_word (char **s, char *delim, int trimws, char **a, char **b)
{
	static char *empty = "";
	*a = *s;
	skip_unitl_delim (s, delim);
	*b = *s;
	skip_delim (s, delim);
	if (*a == *b) {
		*a = empty;
		return 0;
	}
	return 1;
}

/**
 * Internal helper to duplicate a word between two pointers, optionally trimming
 * whitespace.
 */
static char *dup_word (char *a, char *b, int trimws)
{
	if (a == b)
		return strdup ("");
	if (trimws) {
		while (a < b && isspace (*a))
			a++;
		while (b > a && isspace (b[-1]))
			b--;
	}
	return strndup (a, b - a);
}

/**
 * Splits a string into an m-array of strings using a delimiter string.
 *
 * @param ms Handle of the m-array to store strings.
 * @param s Source C-style string.
 * @param delim Delimiter string.
 * @param trimws If non-zero, trims whitespace from results.
 * @return The m-array handle.
 */
int m_str_split (int ms, char *s, char *delim, int trimws)
{
	char *a, *b;
	while (cut_word (&s, delim, trimws, &a, &b)) {
		char *w = dup_word (a, b, trimws);
		m_put (ms, &w);
	}
	return ms;
}

/**
 * Compares an m-array string handle with a C-style string.
 *
 * @param mstr Handle of the m-array string.
 * @param s C-style string.
 * @return 0 if equal, otherwise like strcmp.
 */
int s_strcmp_c (int mstr, const char *s)
{
	if (!s)
		return 1;
	return strcmp (m_str (mstr), s);
}

/**
 * Copies a string from one handle to another with a maximum length.
 *
 * @param dst Destination handle. If <= 0, a new one is allocated.
 * @param src Source handle.
 * @param max Maximum number of characters to copy.
 * @return The destination handle.
 */
int m_strncpy (int dst, int src, int max)
{
	int len = m_len (src);
	if (len > max)
		len = max;
	dst = s_slice (dst, 0, src, 0, len - 1);
	return dst;
}
int s_strncpy (int dst, int src, int max) { return m_strncpy (dst, src, max); }

/**
 * Internal helper to copy elements between m-arrays.
 */
static void element_copy (int dest, int destp, int src, int srcp, int src_count,
			  int width)
{
	for (int i = 0; i < src_count; i++) {
		void *from = mls (src, srcp);
		memcpy (mls (dest, destp), from, width);
		srcp++;
		destp++;
	}
}

/**
 * Copies a range of elements from one m-array to another, handling width
 * differences.
 *
 * @param dest Destination handle.
 * @param destp Destination offset.
 * @param src Source handle.
 * @param srcp Source offset.
 * @param src_count Number of elements to copy.
 * @return The destination handle.
 */
int m_mcopy (int dest, int destp, int src, int srcp, int src_count)
{
	if (src <= 0)
		return dest;
	if (srcp < 0)
		srcp = 0;
	if (src_count < 0 || srcp + src_count > m_len (src))
		src_count = m_len (src) - srcp;
	if (destp < 0)
		destp = m_len (dest);
	if (dest <= 0 || m_width (dest) == m_width (src)) {
		return m_slice (dest, destp, src, srcp, srcp + src_count - 1);
	}
	int dest_len = destp + src_count;
	if (m_len (dest) < dest_len)
		m_setlen (dest, dest_len);
	if (src_count == 0)
		return dest;
	int width = Min (m_width (src), m_width (dest));
	element_copy (dest, destp, src, srcp, src_count, width);
	return dest;
}

/**
 * Fills an m-array with a constant byte.
 *
 * @param ln Handle of the m-array.
 * @param c Byte value.
 * @param w Number of bytes to fill.
 */
void m_memset (int ln, char c, int w)
{
	if (ln <= 0)
		return;
	m_setlen (ln, w);
	memset (m_buf (ln), c, w);
}

/**
 * Compares substrings of two m-array string handles.
 */
int s_strncmp2 (int s0, int p0, int s1, int p1, int len)
{
	return s_subcmp (s0, p0, p0 + len - 1, s1, p1, p1 + len - 1);
}

/**
 * Compares the end of a string buffer with a suffix string buffer.
 *
 * @param str Handle of the string buffer.
 * @param suffix Handle of the suffix string buffer.
 * @return 0 if it matches, otherwise non-zero.
 */
int s_strncmpr (int str, int suffix)
{
	return s_subcmp (str, -s_strlen (suffix), -1, suffix, 0, -1);
}

/**
 * Reads a line from a file into an m-array string buffer.
 *
 * @param buf Handle of the string buffer.
 * @param fp File pointer.
 * @return The length of the line read, or EOF.
 */
int s_readln (int buf, FILE *fp)
{
	int c;
	m_clear (buf);
	while ((c = fgetc (fp)) != EOF) {
		if (c == '\n')
			break;
		m_putc (buf, c);
	}
	if (c == EOF && m_len (buf) == 0)
		return EOF;
	if (m_len (buf) == 0 || CHAR (buf, m_len (buf) - 1) != 0)
		m_putc (buf, 0);
	return m_len (buf) - 1;
}

/**
 * Reads one line from a file and splits it into its fields, separated by the
 * literal string sep, into an m-array of string handles (MFREE_EACH: free the
 * result with m_free(), access a field with m_str (INT (list, i))). An empty
 * or NULL sep makes the whole line a single field. If strip is non-zero,
 * leading/trailing whitespace of every field is removed. A non-zero dest is
 * reused, its previous field handles freed first. Convenient for reading e.g.
 * CSV or colon-separated files (/etc/passwd with sep ":").
 *
 * @param dest Handle of the resulting m-array, or 0 to allocate a new one.
 * @param fp The file to read.
 * @param sep The literal separator string; empty/NULL keeps the whole line
 *            as a single field.
 * @param strip Non-zero to trim whitespace around each field.
 * @return The handle of the m-array of fields. At end of input (or when fp is
 *         NULL) this is an empty list (0 fields), never EOF; test with
 *         m_len (result) == 0.
 */
int s_read_fields (int dest, FILE *fp, const char *sep, int strip)
{
	if (dest) { /* free previous field handles, then clear */
		int p, *d;
		m_foreach (dest, p, d) m_free (*d);
		m_clear (dest);
	} else
		dest = m_alloc (16, sizeof (int), MFREE_EACH);

	if (!fp)
		return dest; /* end of input -> empty list */

	int line = s_new ();
	if (s_readln (line, fp) == EOF) {
		m_free (line);
		return dest; /* end of input -> empty list */
	}

	if (is_empty (sep)) { /* whole line is a single field */
		if (strip)
			s_trim (line);
		m_put (dest,
		       &line); /* transfer ownership, do not m_free(line) */
		return dest;
	}

	int pattern = s_dup (sep);
	dest = s_msplit_trim (dest, line, pattern, strip);
	m_free (pattern);
	m_free (line);
	return dest;
}

/* Ring buffer lock — protects concurrent put/get on shared ring buffers */
#if MLS_THREAD_SAFE
static pthread_mutex_t ring_lock = PTHREAD_MUTEX_INITIALIZER;
#define RING_LOCK() pthread_mutex_lock (&ring_lock)
#define RING_UNLOCK() pthread_mutex_unlock (&ring_lock)
#else
#define RING_LOCK() ((void)0)
#define RING_UNLOCK() ((void)0)
#endif

/**
 * Creates a new ring buffer.
 *
 * @param size The capacity of the ring buffer.
 * @return The handle of the new ring buffer.
 */
int ring_create (int size)
{
	int r = m_create (size + 1, sizeof (int));
	RING_LOCK ();
	lst_t lp = mls_lock_handle (r, 1);
	int *rd = lst_peek (lp, 0);
	size_t *wr = &(lp)->l;
	*rd = -1;
	*wr = 1;
	mls_unlock_handle (lp);
	RING_UNLOCK ();
	return r;
}

/**
 * Checks if a ring buffer is empty.
 *
 * @param r The ring buffer handle.
 * @return 1 if empty, 0 otherwise.
 */
int ring_empty (int r)
{
	RING_LOCK ();
	lst_t lp = mls_lock_handle (r, 0);
	int *rd = lst_peek (lp, 0);
	int ret = (*rd < 0);
	mls_unlock_handle (lp);
	RING_UNLOCK ();
	return ret;
}

/**
 * Checks if a ring buffer is full.
 *
 * @param r The ring buffer handle.
 * @return 1 if full, 0 otherwise.
 */
int ring_full (int r)
{
	RING_LOCK ();
	lst_t lp = mls_lock_handle (r, 0);
	int *rd = lst_peek (lp, 0);
	size_t *wr = &lp->l;
	int ret = (*rd == *wr);
	mls_unlock_handle (lp);
	RING_UNLOCK ();
	return ret;
}

/**
 * Appends an integer to a ring buffer.
 *
 * @param r The ring buffer handle.
 * @param data The integer to append.
 * @return 0 on success, -1 if the buffer is full.
 */
int ring_put (int r, int data)
{
	RING_LOCK ();
	lst_t lp = mls_lock_handle (r, 1);
	int *rd = lst_peek (lp, 0);
	size_t *wr = &lp->l;
	int max = lp->max;
	int *d = lst_peek (lp, *wr);
	if (*rd == *wr) {
		mls_unlock_handle (lp);
		RING_UNLOCK ();
		return -1;
	}
	*d = data;
	if (*rd < 0)
		*rd = *wr;
	(*wr)++;
	if (*wr >= max)
		*wr = 1;
	mls_unlock_handle (lp);
	RING_UNLOCK ();
	return 0;
}

/**
 * Retrieves and removes the oldest integer from a ring buffer.
 *
 * @param r The ring buffer handle.
 * @return The integer retrieved, or -1 if the buffer is empty.
 */
int ring_get (int r)
{
	RING_LOCK ();
	lst_t lp = mls_lock_handle (r, 1);
	int *rd = lst_peek (lp, 0);
	size_t *wr = &lp->l;
	int max = lp->max;
	if (*rd < 0) {
		mls_unlock_handle (lp);
		RING_UNLOCK ();
		return -1;
	}
	int *d = lst_peek (lp, *rd);
	int val = *d;
	(*rd)++;
	if (*rd >= max)
		*rd = 1;
	if (*rd == *wr)
		*rd = -1;
	mls_unlock_handle (lp);
	RING_UNLOCK ();
	return val;
}

/**
 * Frees a ring buffer.
 *
 * @param r The ring buffer handle.
 */
void ring_free (int r) { m_free (r); }

/**
 * Specialized free function for lists containing dynamically allocated strings
 * (char *). Frees each string in the list and optionally the list handle
 * itself.
 *
 * @param list The handle of the string list.
 * @param CLEAR_ONLY If non-zero, the strings are freed and the list is cleared,
 * but the handle remains. If zero, the handle itself is also freed.
 */
void m_free_strings (int list, int CLEAR_ONLY)
{
	int index;
	char **strp;
	if (list < 1)
		return;
	for (index = -1; m_next (list, &index, &strp);) {
		if (*strp)
			free (*strp);
		*strp = NULL;
	}
	if (CLEAR_ONLY)
		m_clear (list);
	else
		m_free (list);
}

/* ------------------------------------------------------------------------
 * Historic m_tool helpers.
 *
 * These used to live in XTCW's utils/m_tool.c.  They are part of the public
 * m_tool.h API, so they belong here now that mls is the single source.
 * ---------------------------------------------------------------------- */

int compare_int (const void *a, const void *b)
{
	const int *a0 = a, *b0 = b;
	return (*a0) - (*b0);
}

void m_free_ptr (void *d) { m_free (*(int *)d); }

void m_free_user (int m, void (*free_h) (void *), int only_clear)
{
	void *d;
	int p;
	m_foreach (m, p, d)
		free_h (d);
	if (only_clear)
		m_clear (m);
	else
		m_free (m);
}

void m_clear_user (int m, void (*free_h) (void *))
{
	m_free_user (m, free_h, 1);
}

/* free a list of lists */
void m_free_list (int m)
{
	if (!m)
		return;
	if (m_width (m) < sizeof (int)) {
		ERR ("expected array of handles/int but list %d has width %d", m,
		     (int)m_width (m));
	}
	m_free_user (m, m_free_ptr, 0);
}

/* clear a list of lists */
void m_clear_list (int m) { m_free_user (m, m_free_ptr, 1); }

/* free a list of (malloced char*) */
void m_free_stringlist (int m) { m_free_user (m, free, 0); }

/* clear a list of (malloced char*) */
void m_clear_stringlist (int m) { m_free_user (m, free, 1); }

void m_concat (int a, int b)
{
	if (!a || !b)
		return;
	int p;
	void *d;
	m_foreach (b, p, d)
		m_put (a, d);
}

/* split a string by one character *delm into multiple m-array strings */
int m_split_list (const char *s, const char *delm)
{
	int ls = m_create (2, sizeof (int));
	int w = 0;
	int p = 0;
	int ch;

	do {
		ch = s[p];
		if (!w) {
			w = m_create (10, 1);
			m_put (ls, &w);
		}

		if (ch == *delm || ch == 0) {
			m_putc (w, 0);
			w = 0;
		} else {
			m_putc (w, s[p]);
		}
		p++;
	} while (ch);

	return ls;
}

/* copy from s to buf[p] until *s == ch */
int leftstr (int buf, int p, const char *s, int ch)
{
	int w;
	if (buf < 2)
		buf = m_create (10, 1);
	m_setlen (buf, (size_t)p);

	if (s)
		while ((w = *s++)) {
			if (w == ch || w == 0)
				break;
			m_putc (buf, w);
		}
	m_putc (buf, 0);
	return buf;
}

/* insert key into the sorted array m unless it already exists */
int lookup_int (int m, int key)
{
	void *obj = calloc (1, m_width (m));
	memcpy (obj, &key, sizeof (key));
	int p = m_binsert (m, obj, cmp_int, 0);
	free (obj);
	if (p < 0) {
		return (-p) - 1;
	}
	TRACE (1, "ADD pos:%d key:%d", p, key);
	return p;
}

int s_warn (int m)
{
	if (m) {
		if (m_width (m) != 1)
			WARN ("mstring %d to width: %d bytes", m,
			      (int)m_width (m));
		if (m_len (m) && CHAR (m, m_len (m) - 1) != 0)
			WARN ("mstring %d not zero terminated", m);
	}
	return 0;
}

void m_map (int m, int (*fn) (int m, int p, void *ctx), void *ctx)
{
	if (m == 0 || fn == 0)
		return;
	int n = (int)m_len (m);
	for (int i = 0; i < n; i++)
		fn (m, i, ctx);
}

int m_str_va_app (int m, va_list ap)
{
	char *name;
	while ((name = va_arg (ap, char *)) != NULL) {
		name = strdup (name);
		m_put (m, &name);
	}
	return m;
}

int m_str_app (int m, ...)
{
	va_list ap;
	if (!m)
		m = m_create (3, sizeof (char *));
	va_start (ap, m);
	m_str_va_app (m, ap);
	va_end (ap);
	return m;
}

/* treat shorter strings as being lower than longer strings */
int cmp_mstr_fast (const void *a, const void *b)
{
	int k1 = *(const int *)a;
	int k2 = *(const int *)b;
	TRACE (1, "cmp %s %s", CHARP (k1), CHARP (k2));
	if (m_len (k1) < m_len (k2))
		return -1;
	if (m_len (k1) > m_len (k2))
		return 1;
	return m_cmp (k1, k2);
}

int cmp_mstr_cstr_fast (const void *key, const void *b)
{
	const char *const *s = key;
	int mstr = *(const int *)b;
	return -s_strcmp_c (mstr, *s);
}

int s_regex (int res, char *regex, int buf)
{
	m_regex (res, regex, m_str (buf));
	return (int)m_len (res);
}

/*
 * glob_match - Shell-style pattern matching, like !fnmatch(pat, str, 0).
 * Ripped from the Linux kernel 6.8 source /lib/glob.c (dual MIT/GPL).
 *
 * Pattern metacharacters: ?, *, [ and \.  Unlike the shell, / and a leading
 * . are not treated specially.  An opening bracket without a matching close
 * is matched literally.  Character classes are complemented by a leading !.
 */
bool glob_match (char const *pat, char const *str, const char **a,
		 const char **b)
{
	char const *back_pat = NULL, *back_str;
	if (a)
		*a = NULL;

	for (;;) {
		unsigned char c = *str++;
		unsigned char d = *pat++;

		switch (d) {
		case '(': /* start expression */
			if (a)
				*a = --str;
			break;
		case ')': /* stop expr */
			if (b)
				*b = --str;
			break;
		case '?': /* Wildcard: anything but nul */
			if (c == '\0')
				return false;
			break;
		case '*':                  /* Any-length wildcard */
			if (*pat == '\0') /* Optimize trailing * case */
				return true;
			back_pat = pat;
			back_str = --str; /* Allow zero-length match */
			break;
		case '[': { /* Character class */
			bool match = false, inverted = (*pat == '!');
			char const *class = pat + inverted;
			unsigned char a0 = *class++;

			do {
				unsigned char b0 = a0;

				if (a0 == '\0') /* Malformed */
					goto literal;

				if (class[0] == '-' && class[1] != ']') {
					b0 = class[1];

					if (b0 == '\0')
						goto literal;

					class += 2;
				}
				match |= (a0 <= c && c <= b0);
			} while ((a0 = *class++) != ']');

			if (match == inverted)
				goto backtrack;
			pat = class;
		} break;
		case '\\':
			d = *pat++;
			/* fallthrough */
		default: /* Literal character */
		literal:
			if (c == d) {
				if (d == '\0')
					return true;
				break;
			}
		backtrack:
			if (c == '\0' || !back_pat)
				return false; /* No point continuing */
			/* Try again from last *, one character later in str. */
			pat = back_pat;
			str = ++back_str;
			break;
		}
	}
}
