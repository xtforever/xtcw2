#include "m_http_server.h"
#include "m_http.h"
#include "m_tool.h"
#include "table.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define MP_DEFAULT_MAX_PARTS 32
#define MP_DEFAULT_MAX_HEADER_SIZE (8u * 1024u)
#define MP_DEFAULT_MAX_PART_SIZE (64u * 1024u * 1024u)
#define MP_DEFAULT_MAX_BODY_SIZE (64u * 1024u * 1024u)
#define SERVER_DEFAULT_MAX_BODY (64u * 1024u * 1024u)
#define SERVER_DEFAULT_TIMEOUT_MS 60000

static int s_copy_cstr (const char *s)
{
	if (!s)
		return 0;
	int h = m_alloc (0, 1, MFREE);
	s_app1 (h, (char *)s);
	return h;
}

/* ---- multipart/form-data ------------------------------------------------ */

static const char *multipart_error_strings[] = {"OK",
						"Invalid multipart data",
						"Multipart body too large",
						"Multipart part too large",
						"Multipart header too large",
						"Too many multipart parts"};

const char *http_multipart_error_string (http_multipart_error_t error)
{
	if (error >= HTTP_MULTIPART_OK &&
	    error <= HTTP_MULTIPART_TOO_MANY_PARTS)
		return multipart_error_strings[error];
	return "Unknown multipart error";
}

void http_multipart_init (http_multipart_t *mp)
{
	if (!mp)
		return;
	memset (mp, 0, sizeof (*mp));
	mp->max_parts = MP_DEFAULT_MAX_PARTS;
	mp->max_header_size = MP_DEFAULT_MAX_HEADER_SIZE;
	mp->max_part_size = MP_DEFAULT_MAX_PART_SIZE;
	mp->max_body_size = MP_DEFAULT_MAX_BODY_SIZE;
	mp->error = HTTP_MULTIPART_OK;
}

static void multipart_free_parts (http_multipart_t *mp)
{
	if (mp->parts > 0) {
		http_multipart_part_t *p = m_buf (mp->parts);
		for (int i = 0; i < mp->count; i++) {
			if (p[i].name > 0)
				m_free (p[i].name);
			if (p[i].filename > 0)
				m_free (p[i].filename);
			if (p[i].content_type > 0)
				m_free (p[i].content_type);
			if (p[i].data > 0)
				m_free (p[i].data);
		}
		m_free (mp->parts);
	}
	mp->parts = 0;
	mp->count = 0;
}

void http_multipart_free (http_multipart_t *mp)
{
	if (!mp)
		return;
	if (mp->boundary > 0)
		m_free (mp->boundary);
	mp->boundary = 0;
	multipart_free_parts (mp);
	mp->error = HTTP_MULTIPART_OK;
}

static void multipart_reset (http_multipart_t *mp) { http_multipart_free (mp); }

int http_multipart_count (http_multipart_t *mp) { return mp ? mp->count : 0; }

int http_multipart_part_at (http_multipart_t *mp, int index,
			    http_multipart_part_t *out)
{
	if (!mp || !out || index < 0 || index >= mp->count || mp->parts <= 0)
		return -1;
	http_multipart_part_t *p = m_buf (mp->parts);
	*out = p[index];
	return 0;
}

int http_multipart_find (http_multipart_t *mp, const char *name)
{
	if (!mp || !name || mp->parts <= 0)
		return -1;
	http_multipart_part_t *p = m_buf (mp->parts);
	for (int i = 0; i < mp->count; i++) {
		if (p[i].name > 0 && strcmp (m_str (p[i].name), name) == 0)
			return i;
	}
	return -1;
}

static int ascii_ieq (const unsigned char *a, size_t alen, const char *b)
{
	size_t blen = strlen (b);
	if (alen != blen)
		return 0;
	for (size_t i = 0; i < alen; i++) {
		unsigned char ca = a[i];
		unsigned char cb = (unsigned char)b[i];
		if (ca >= 'A' && ca <= 'Z')
			ca = (unsigned char)(ca - 'A' + 'a');
		if (cb >= 'A' && cb <= 'Z')
			cb = (unsigned char)(cb - 'A' + 'a');
		if (ca != cb)
			return 0;
	}
	return 1;
}

static void trim_span (const unsigned char *s, size_t *a, size_t *b)
{
	while (*a < *b && (s[*a] == ' ' || s[*a] == '\t'))
		(*a)++;
	while (*b > *a && (s[*b - 1] == ' ' || s[*b - 1] == '\t'))
		(*b)--;
}

/* No CR/LF/NUL or other control characters in a decoded value. */
static int value_has_no_ctl (const unsigned char *s, size_t len)
{
	for (size_t i = 0; i < len; i++) {
		if (s[i] < 32 || s[i] == 127)
			return 0;
	}
	return 1;
}

static int bytes_to_string (const unsigned char *s, size_t len)
{
	int h = m_alloc (len + 1, 1, MFREE);
	if (len > 0)
		m_write (h, 0, s, len);
	m_putc (h, 0);
	return h;
}

static int bytes_to_data (const unsigned char *s, size_t len)
{
	int h = m_alloc (len, 1, MFREE);
	if (len > 0)
		m_write (h, 0, s, len);
	return h;
}

typedef struct {
	const unsigned char *key;
	size_t key_len;
	const unsigned char *val;
	size_t val_len;
	int quoted;
} mp_param_t;

/* Parse the next `key=value` parameter. Returns 1 on a parameter, 0 at the
 * end, -1 on malformed syntax. Quoted values keep their backslash escapes in
 * val/val_len; decode_param() removes them. */
static int next_param (const unsigned char *s, size_t len, size_t *pos,
		       mp_param_t *p)
{
	size_t i = *pos;
	while (i < len && (s[i] == ';' || s[i] == ' ' || s[i] == '\t'))
		i++;
	if (i >= len)
		return 0;

	size_t ka = i;
	while (i < len && s[i] != '=' && s[i] != ';')
		i++;
	size_t kb = i;
	trim_span (s, &ka, &kb);
	if (ka == kb || i >= len || s[i] != '=')
		return -1;
	i++;
	while (i < len && (s[i] == ' ' || s[i] == '\t'))
		i++;

	p->key = s + ka;
	p->key_len = kb - ka;

	if (i < len && s[i] == '"') {
		i++;
		size_t va = i;
		while (i < len) {
			if (s[i] == '\\') {
				i += 2;
				continue;
			}
			if (s[i] == '"')
				break;
			i++;
		}
		if (i >= len)
			return -1;
		p->val = s + va;
		p->val_len = i - va;
		p->quoted = 1;
		i++;
		while (i < len && (s[i] == ' ' || s[i] == '\t'))
			i++;
		if (i < len && s[i] != ';')
			return -1;
	} else {
		size_t va = i;
		while (i < len && s[i] != ';')
			i++;
		size_t vb = i;
		while (vb > va && (s[vb - 1] == ' ' || s[vb - 1] == '\t'))
			vb--;
		p->val = s + va;
		p->val_len = vb - va;
		p->quoted = 0;
	}
	*pos = i;
	return 1;
}

/* Decode a parameter value into a string handle. Returns 0 on error (control
 * characters or allocation failure). *out_len excludes the NUL terminator. */
static int decode_param (const mp_param_t *p, size_t *out_len)
{
	int h = m_alloc (p->val_len + 1, 1, MFREE);
	unsigned char *dst = m_buf (h);
	size_t o = 0;

	for (size_t i = 0; i < p->val_len; i++) {
		unsigned char c = p->val[i];
		if (p->quoted && c == '\\' && i + 1 < p->val_len)
			c = p->val[++i];
		dst[o++] = c;
	}
	if (!value_has_no_ctl (dst, o)) {
		m_free (h);
		return 0;
	}
	dst[o] = 0;
	m_setlen (h, o + 1);
	*out_len = o;
	return h;
}

static int parse_content_type_boundary (int ct_h, int *boundary)
{
	size_t len = (size_t)s_strlen (ct_h);
	const unsigned char *s = m_buf (ct_h);
	size_t semi = 0;

	while (semi < len && s[semi] != ';')
		semi++;
	size_t a = 0, b = semi;
	trim_span (s, &a, &b);
	if (!ascii_ieq (s + a, b - a, "multipart/form-data"))
		return 0;

	size_t pos = semi;
	int found = 0;
	int bh = 0;
	while (1) {
		mp_param_t p;
		int r = next_param (s, len, &pos, &p);
		if (r == 0)
			break;
		if (r < 0) {
			if (bh > 0)
				m_free (bh);
			return 0;
		}
		if (!ascii_ieq (p.key, p.key_len, "boundary"))
			continue;
		if (found) {
			if (bh > 0)
				m_free (bh);
			return 0;
		}
		size_t vlen = 0;
		bh = decode_param (&p, &vlen);
		if (bh <= 0 || vlen < 1 || vlen > 70) {
			if (bh > 0)
				m_free (bh);
			return 0;
		}
		found = 1;
	}
	if (!found) {
		if (bh > 0)
			m_free (bh);
		return 0;
	}
	*boundary = bh;
	return 1;
}

/* Parse a Content-Disposition header value. On success sets *name (required)
 * and *filename (0 when absent); caller owns the returned handles. */
static int parse_content_disposition (const unsigned char *s, size_t len,
				      int *name, int *filename)
{
	size_t i = 0;
	while (i < len && (s[i] == ' ' || s[i] == '\t'))
		i++;
	size_t ma = i;
	while (i < len && s[i] != ';' && s[i] != ' ' && s[i] != '\t')
		i++;
	size_t mb = i;
	if (ma == mb || !ascii_ieq (s + ma, mb - ma, "form-data"))
		return -1;

	size_t pos = i;
	int have_name = 0, have_filename = 0;
	int nh = 0, fh = 0;
	while (1) {
		mp_param_t p;
		int r = next_param (s, len, &pos, &p);
		if (r == 0)
			break;
		if (r < 0)
			goto fail;
		if (ascii_ieq (p.key, p.key_len, "name")) {
			if (have_name)
				goto fail;
			size_t vlen = 0;
			nh = decode_param (&p, &vlen);
			if (nh <= 0 || vlen == 0)
				goto fail;
			have_name = 1;
		} else if (ascii_ieq (p.key, p.key_len, "filename")) {
			if (have_filename)
				goto fail;
			size_t vlen = 0;
			fh = decode_param (&p, &vlen);
			if (fh <= 0)
				goto fail;
			have_filename = 1;
		}
	}
	if (!have_name)
		goto fail;
	*name = nh;
	*filename = fh;
	return 0;
fail:
	if (nh > 0)
		m_free (nh);
	if (fh > 0)
		m_free (fh);
	return -1;
}

static int header_name_is (const unsigned char *s, size_t len, const char *name)
{
	return ascii_ieq (s, len, name);
}

static int parse_part_headers (const unsigned char *s, size_t len,
			       http_multipart_part_t *part)
{
	int name = 0, filename = 0, content_type = 0;
	int have_cd = 0, have_name = 0;
	size_t pos = 0;

	while (pos < len) {
		size_t end = pos;
		while (end + 1 < len && !(s[end] == '\r' && s[end + 1] == '\n'))
			end++;
		size_t line_end = (end + 1 < len) ? end : len;

		size_t colon = pos;
		while (colon < line_end && s[colon] != ':')
			colon++;
		if (colon == line_end)
			goto fail;

		size_t ka = pos, kb = colon;
		trim_span (s, &ka, &kb);
		if (ka == kb || !value_has_no_ctl (s + ka, kb - ka))
			goto fail;

		size_t va = colon + 1, vb = line_end;
		trim_span (s, &va, &vb);

		if (header_name_is (s + ka, kb - ka, "content-disposition")) {
			if (have_cd)
				goto fail;
			have_cd = 1;
			if (parse_content_disposition (s + va, vb - va, &name,
						       &filename) != 0)
				goto fail;
			if (name > 0)
				have_name = 1;
		} else if (header_name_is (s + ka, kb - ka, "content-type")) {
			if (va == vb || !value_has_no_ctl (s + va, vb - va))
				goto fail;
			if (content_type > 0)
				m_free (content_type);
			content_type = bytes_to_string (s + va, vb - va);
		}
		/* Unknown headers are ignored. */

		pos = (end + 1 < len) ? end + 2 : len;
	}

	if (!have_cd || !have_name)
		goto fail;

	part->name = name;
	part->filename = filename;
	part->content_type = content_type;
	return 0;
fail:
	if (name > 0)
		m_free (name);
	if (filename > 0)
		m_free (filename);
	if (content_type > 0)
		m_free (content_type);
	return -1;
}

static int boundary_at (const unsigned char *p, const char *boundary,
			size_t blen)
{
	return p[0] == '-' && p[1] == '-' &&
	       memcmp (p + 2, boundary, blen) == 0;
}

/* Locate the first boundary. It must be at the body start or preceded by
 * CRLF, and followed by CRLF or "--". Returns the offset just after the
 * boundary token, or -1. */
static int first_boundary (const unsigned char *b, size_t n,
			   const char *boundary, size_t blen, size_t *after)
{
	size_t dlen = blen + 2;
	size_t scan = 0;

	while (scan < n) {
		size_t cand = SIZE_MAX;
		if (scan == 0 && n >= dlen && boundary_at (b, boundary, blen)) {
			cand = 0;
		} else {
			size_t i = scan;
			while (i + 2 + dlen <= n) {
				if (b[i] == '\r' && b[i + 1] == '\n' &&
				    boundary_at (b + i + 2, boundary, blen)) {
					cand = i + 2;
					break;
				}
				i++;
			}
		}
		if (cand == SIZE_MAX)
			return -1;
		size_t a = cand + dlen;
		if (a + 1 < n && ((b[a] == '\r' && b[a + 1] == '\n') ||
				  (b[a] == '-' && b[a + 1] == '-'))) {
			*after = a;
			return 0;
		}
		scan = cand + 1;
		if (scan == 0)
			scan = 1;
	}
	return -1;
}

/* Find the next "\r\n--boundary" delimiter at or after from. Only accepts it
 * when followed by CRLF or "--", so boundary-like file content does not split
 * a part. data_end is the CRLF position, after is just past the boundary. */
static int next_boundary (const unsigned char *b, size_t n, size_t from,
			  const char *boundary, size_t blen, size_t *data_end,
			  size_t *after)
{
	size_t dlen = blen + 2;
	size_t i = from;

	while (i + 2 + dlen <= n) {
		if (b[i] == '\r' && b[i + 1] == '\n' &&
		    boundary_at (b + i + 2, boundary, blen)) {
			size_t a = i + 2 + dlen;
			if (a + 1 < n && ((b[a] == '\r' && b[a + 1] == '\n') ||
					  (b[a] == '-' && b[a + 1] == '-'))) {
				*data_end = i;
				*after = a;
				return 0;
			}
		}
		i++;
	}
	return -1;
}

/* 0 = found, -1 = missing/truncated, -2 = exceeds max_header_size. */
static int find_header_end (const unsigned char *b, size_t n, size_t start,
			    size_t max, size_t *out)
{
	size_t i = start;
	while (i + 3 < n) {
		if (i - start > max)
			return -2;
		if (b[i] == '\r' && b[i + 1] == '\n' && b[i + 2] == '\r' &&
		    b[i + 3] == '\n') {
			*out = i;
			return 0;
		}
		i++;
	}
	if (n - start > max)
		return -2;
	return -1;
}

int http_multipart_parse (http_multipart_t *mp, int content_type_h, int body_h)
{
	if (!mp)
		return -1;

	multipart_reset (mp);
	if (content_type_h <= 0 || body_h <= 0) {
		mp->error = HTTP_MULTIPART_INVALID;
		return -1;
	}

	int boundary = 0;
	if (!parse_content_type_boundary (content_type_h, &boundary)) {
		mp->error = HTTP_MULTIPART_INVALID;
		return -1;
	}

	const unsigned char *b = m_buf (body_h);
	size_t n = m_len (body_h);
	if (n > mp->max_body_size) {
		m_free (boundary);
		mp->error = HTTP_MULTIPART_BODY_SIZE;
		return -1;
	}

	const char *bd = m_str (boundary);
	size_t blen = (size_t)s_strlen (boundary);
	size_t after = 0;

	if (first_boundary (b, n, bd, blen, &after) != 0) {
		m_free (boundary);
		mp->error = HTTP_MULTIPART_INVALID;
		return -1;
	}

	http_multipart_error_t err = HTTP_MULTIPART_OK;
	while (1) {
		if (after + 1 >= n) {
			err = HTTP_MULTIPART_INVALID;
			break;
		}
		if (b[after] == '-' && b[after + 1] == '-')
			break; /* closing boundary; epilogue ignored */
		if (b[after] != '\r' || b[after + 1] != '\n') {
			err = HTTP_MULTIPART_INVALID;
			break;
		}

		size_t header_start = after + 2;
		size_t header_end = 0;
		int hr = find_header_end (b, n, header_start,
					  mp->max_header_size, &header_end);
		if (hr == -2) {
			err = HTTP_MULTIPART_HEADER_SIZE;
			break;
		}
		if (hr != 0) {
			err = HTTP_MULTIPART_INVALID;
			break;
		}

		size_t data_start = header_end + 4;
		size_t data_end = 0, next_after = 0;
		if (next_boundary (b, n, data_start, bd, blen, &data_end,
				   &next_after) != 0) {
			err = HTTP_MULTIPART_INVALID;
			break;
		}
		if (data_end - data_start > mp->max_part_size) {
			err = HTTP_MULTIPART_PART_SIZE;
			break;
		}
		if (mp->count >= (int)mp->max_parts) {
			err = HTTP_MULTIPART_TOO_MANY_PARTS;
			break;
		}

		http_multipart_part_t part;
		memset (&part, 0, sizeof (part));
		if (parse_part_headers (b + header_start,
					header_end - header_start,
					&part) != 0) {
			err = HTTP_MULTIPART_INVALID;
			break;
		}
		part.data =
			bytes_to_data (b + data_start, data_end - data_start);

		if (mp->parts <= 0)
			mp->parts = m_alloc (0, sizeof (part), MFREE);
		m_write (mp->parts, m_len (mp->parts), &part, 1);
		mp->count++;
		after = next_after;
	}

	if (err != HTTP_MULTIPART_OK) {
		multipart_reset (mp);
		m_free (boundary);
		mp->error = err;
		return -1;
	}

	mp->boundary = boundary;
	mp->error = HTTP_MULTIPART_OK;
	return 0;
}

int http_server_parse_multipart (http_parser_t *req, http_multipart_t *mp)
{
	if (!req || !mp || req->headers <= 0 || req->body <= 0) {
		if (mp)
			mp->error = HTTP_MULTIPART_INVALID;
		return -1;
	}
	int ct = tbl_get_handle (req->headers, "content-type");
	if (ct <= 0) {
		mp->error = HTTP_MULTIPART_INVALID;
		return -1;
	}
	return http_multipart_parse (mp, ct, req->body);
}

static int route_target (int child, route_type_t *type)
{
	const char *f = hdf_get_property (child, "file");
	const char *j = hdf_get_property (child, "json");
	const char *t = hdf_get_property (child, "text");
	if (f) {
		*type = ROUTE_TYPE_FILE;
		return s_copy_cstr (f);
	}
	if (j) {
		*type = ROUTE_TYPE_JSON;
		return s_copy_cstr (j);
	}
	if (t) {
		*type = ROUTE_TYPE_TEXT;
		return s_copy_cstr (t);
	}
	*type = ROUTE_TYPE_ECHO;
	return 0;
}

static void server_add_route (int routes, int child)
{
	const char *path = hdf_get_property (child, "path");
	if (!path)
		return;
	route_type_t type;
	int target = route_target (child, &type);
	// Create route handle: [type, target_handle]
	int route_h = m_alloc (2, sizeof (int), MFREE_EACH);
	m_puti (route_h, type);
	m_puti (route_h, target);
	tbl_set_handle_str (routes, s_copy_cstr (path), route_h);
}

http_server_config_t http_server_config_load (int h)
{
	http_server_config_t conf;
	memset (&conf, 0, sizeof (conf));

	int server_node = hdf_find_node (h, "server");
	if (server_node <= 0)
		server_node = h;

	conf.port = hdf_get_int (server_node, "port", 8080);
	conf.host = s_copy_cstr (hdf_get_property (server_node, "host"));
	if (!conf.host)
		conf.host = s_copy_cstr ("0.0.0.0");
	conf.root_dir = s_copy_cstr (hdf_get_property (server_node, "root"));

	int max_body = hdf_get_int (server_node, "max_body_size", 0);
	conf.max_body_size =
		max_body > 0 ? (size_t)max_body : SERVER_DEFAULT_MAX_BODY;
	conf.timeout_ms = hdf_get_int (server_node, "timeout_ms",
				       SERVER_DEFAULT_TIMEOUT_MS);
	if (conf.timeout_ms < 0)
		conf.timeout_ms = SERVER_DEFAULT_TIMEOUT_MS;

	conf.routes = tbl_create ();

	int children = hdf_get_children (server_node);
	for (int i = 0; i < m_len (children); i++) {
		int child = INT (children, i);
		if (hdf_get_type (child) != HDF_TYPE_LIST)
			continue;
		int sc = hdf_get_children (child);
		const char *val =
			m_len (sc) > 0 ? hdf_get_value (INT (sc, 0)) : NULL;
		if (val && strcmp (val, "route") == 0)
			server_add_route (conf.routes, child);
	}

	return conf;
}

void http_server_config_free (http_server_config_t *conf)
{
	if (conf->host > 0)
		m_free (conf->host);
	if (conf->root_dir > 0)
		m_free (conf->root_dir);
	if (conf->routes > 0)
		tbl_free (conf->routes);
}

static void deadline_init (struct timespec *deadline, int timeout_ms)
{
	clock_gettime (CLOCK_MONOTONIC, deadline);
	deadline->tv_sec += timeout_ms / 1000;
	deadline->tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
	if (deadline->tv_nsec >= 1000000000L) {
		deadline->tv_sec++;
		deadline->tv_nsec -= 1000000000L;
	}
}

/* Remaining milliseconds, 0 when the deadline has passed. */
static long deadline_remaining_ms (const struct timespec *deadline)
{
	struct timespec now;
	clock_gettime (CLOCK_MONOTONIC, &now);
	int64_t ns = (int64_t)(deadline->tv_sec - now.tv_sec) * 1000000000LL +
		     (deadline->tv_nsec - now.tv_nsec);
	if (ns <= 0)
		return 0;
	return (long)((ns + 999999LL) / 1000000LL);
}

static int set_socket_timeout (int fd, int option,
			       const struct timespec *deadline)
{
	if (!deadline)
		return 0;
	long ms = deadline_remaining_ms (deadline);
	if (ms <= 0)
		return -1;
	struct timeval tv;
	tv.tv_sec = ms / 1000;
	tv.tv_usec = (ms % 1000) * 1000;
	if (setsockopt (fd, SOL_SOCKET, option, &tv, sizeof (tv)) < 0)
		return -1;
	return 0;
}

static int write_all (int fd, const void *buf, size_t len,
		      const struct timespec *deadline)
{
	const char *p = buf;
	while (len > 0) {
		if (set_socket_timeout (fd, SO_SNDTIMEO, deadline) < 0)
			return -1;
		ssize_t n = write (fd, p, len);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			if (errno == EAGAIN || errno == EWOULDBLOCK)
				return -1;
			return -1;
		}
		if (n == 0)
			return -1;
		p += n;
		len -= (size_t)n;
	}
	return 0;
}

static void send_response (int client_fd, int status, const char *status_text,
			   const char *content_type, const char *body,
			   size_t body_len, const struct timespec *deadline)
{
	if (!body)
		body_len = 0;
	int resp_h = m_alloc (0, 1, MFREE);
	s_printf (resp_h, 0,
		  "HTTP/1.1 %d %s\r\n"
		  "Content-Type: %s\r\n"
		  "Content-Length: %zu\r\n"
		  "Connection: close\r\n\r\n",
		  status, status_text, content_type, body_len);
	size_t header_len = (size_t)s_strlen (resp_h);
	if (body && body_len > 0)
		m_write (resp_h, header_len, body, body_len);
	write_all (client_fd, m_buf (resp_h), header_len + body_len, deadline);
	m_free (resp_h);
}

static void serve_file (int client_fd, const char *path,
			const struct timespec *deadline)
{
	FILE *fp = fopen (path, "r");
	if (!fp) {
		send_response (client_fd, 404, "Not Found", "text/plain",
			       "Not Found", 9, deadline);
		return;
	}
	fseek (fp, 0, SEEK_END);
	long fsize = ftell (fp);
	fseek (fp, 0, SEEK_SET);
	char *buf = malloc (fsize);
	fread (buf, 1, fsize, fp);
	fclose (fp);
	send_response (client_fd, 200, "OK", "text/plain", buf, fsize,
		       deadline);
	free (buf);
}

static void handle_request (int client_fd, http_server_config_t *conf)
{
	char buffer[4096];
	int data_h = m_alloc (0, 1, MFREE);
	http_parser_t p;
	http_parser_init_request (&p);
	p.max_body_size = conf->max_body_size > 0 ? conf->max_body_size
						  : SERVER_DEFAULT_MAX_BODY;

	struct timespec deadline;
	const struct timespec *dl = NULL;
	if (conf->timeout_ms > 0) {
		deadline_init (&deadline, conf->timeout_ms);
		dl = &deadline;
	}

	size_t limit = p.max_body_size +
		       (size_t)(p.max_headers + 2) * p.max_header_line;
	int timed_out = 0;
	int too_large = 0;
	while (1) {
		if (set_socket_timeout (client_fd, SO_RCVTIMEO, dl) < 0) {
			timed_out = 1;
			break;
		}
		ssize_t bytes_read = read (client_fd, buffer, sizeof (buffer));
		if (bytes_read < 0) {
			if (errno == EINTR)
				continue;
			if (errno == EAGAIN || errno == EWOULDBLOCK)
				timed_out = 1;
			break;
		}
		if (bytes_read == 0)
			break;
		m_write (data_h, m_len (data_h), buffer, (size_t)bytes_read);
		if ((size_t)m_len (data_h) > limit) {
			// guards streams that never reach a CRLF/DONE
			send_response (client_fd, 413, "Payload Too Large",
				       "text/plain", "Request too large", 17,
				       dl);
			too_large = 1;
			break;
		}
		if (http_parse (&p, data_h) == -1 || p.state == HTTP_STATE_DONE)
			break;
	}

	if (!timed_out && !too_large && p.state == HTTP_STATE_ERROR) {
		const char *msg = http_error_string (p.error);
		send_response (client_fd, 400, "Bad Request", "text/plain", msg,
			       strlen (msg), dl);
	} else if (!timed_out && !too_large && p.state == HTTP_STATE_DONE) {
		const char *uri = m_str (p.uri);
		int route_h = tbl_get_handle (conf->routes, uri);
		if (route_h > 0) {
			int type = INT (route_h, 0);
			int target = INT (route_h, 1);
			switch (type) {
			case ROUTE_TYPE_FILE:
				serve_file (client_fd, m_str (target), dl);
				break;
			case ROUTE_TYPE_JSON:
				send_response (client_fd, 200, "OK",
					       "application/json",
					       m_str (target), m_len (target),
					       dl);
				break;
			case ROUTE_TYPE_TEXT:
				send_response (client_fd, 200, "OK",
					       "text/plain", m_str (target),
					       m_len (target), dl);
				break;
			case ROUTE_TYPE_ECHO:
				send_response (client_fd, 200, "OK",
					       "text/plain", m_str (p.body),
					       m_len (p.body), dl);
				break;
			}
		} else if (conf->root_dir > 0) {
			if (!http_validate_uri_path (uri)) {
				send_response (client_fd, 403, "Forbidden",
					       "text/plain", "Forbidden", 9,
					       dl);
			} else {
				int full_path = m_alloc (0, 1, MFREE);
				s_app (full_path, m_str (conf->root_dir), uri,
				       NULL);
				serve_file (client_fd, m_str (full_path), dl);
				m_free (full_path);
			}
		} else {
			send_response (client_fd, 404, "Not Found",
				       "text/plain", "Not Found", 9, dl);
		}
	}

	m_free (data_h);
	http_parser_free (&p);
	close (client_fd);
}

void http_server_run (http_server_config_t *conf)
{
	int server_fd, client_fd;
	struct sockaddr_in address;
	int opt = 1;
	int addrlen = sizeof (address);

	signal (SIGPIPE, SIG_IGN);
	if ((server_fd = socket (AF_INET, SOCK_STREAM, 0)) == 0)
		return;
	setsockopt (server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof (opt));

	address.sin_family = AF_INET;
	address.sin_addr.s_addr = inet_addr (m_str (conf->host));
	address.sin_port = htons (conf->port);

	if (bind (server_fd, (struct sockaddr *)&address, sizeof (address)) < 0)
		return;
	if (listen (server_fd, 10) < 0)
		return;

	printf ("HDF Configured Server listening on %s:%d\n",
		m_str (conf->host), conf->port);

	while (1) {
		if ((client_fd = accept (server_fd, (struct sockaddr *)&address,
					 (socklen_t *)&addrlen)) < 0) {
			if (errno == EINTR)
				continue;
			break;
		}
		handle_request (client_fd, conf);
	}
	close (server_fd);
}
