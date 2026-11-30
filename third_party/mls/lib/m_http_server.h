#ifndef M_HTTP_SERVER_H
#define M_HTTP_SERVER_H

#include "m_hdf.h"
#include "m_http.h"
#include "mls.h"

typedef struct {
	int port;
	int host;	      // string handle
	int root_dir;	      // string handle
	int routes;	      // table handle: path -> route_info handle
	size_t max_body_size; // request body limit, default 64 MiB
	int timeout_ms;	      // whole-request deadline, 0 = no timeout
} http_server_config_t;

/* multipart/form-data parsing ------------------------------------------- */

typedef enum {
	HTTP_MULTIPART_OK = 0,
	HTTP_MULTIPART_INVALID,
	HTTP_MULTIPART_BODY_SIZE,
	HTTP_MULTIPART_PART_SIZE,
	HTTP_MULTIPART_HEADER_SIZE,
	HTTP_MULTIPART_TOO_MANY_PARTS
} http_multipart_error_t;

/* One form part. All members are string handles owned by http_multipart_t:
 *   name          required field name
 *   filename      0 if the part has no filename parameter
 *   content_type  0 if the part has no Content-Type header
 *   data          binary bytes; m_len(data) is the exact byte count (no NUL
 *                 terminator is appended)
 * Use http_multipart_part_at() to copy the handles; the caller must not free
 * them. They stay valid until the next parse or http_multipart_free(). */
typedef struct {
	int name;
	int filename;
	int content_type;
	int data;
} http_multipart_part_t;

typedef struct {
	int boundary; // string handle, valid after a successful parse
	int parts;    // internal array handle; 0 until the first part is parsed
	int count;
	size_t max_parts;	// default 32
	size_t max_header_size; // default 8192 bytes per part header block
	size_t max_part_size;	// default 64 MiB
	size_t max_body_size;	// default 64 MiB
	http_multipart_error_t error;
} http_multipart_t;

/* Initialise with the default limits. The caller may change the max_* fields
 * before parsing. Does not allocate the parts array. */
void http_multipart_init (http_multipart_t *mp);

/* Free boundary/parts and reset count/error. Safe on a zeroed struct and safe
 * to call repeatedly. Limits are left untouched. */
void http_multipart_free (http_multipart_t *mp);

/* Parse content_type_h (the Content-Type header value) and body_h (raw bytes,
 * m_len(body_h) bytes). On success returns 0 and fills mp->boundary/parts.
 * On error returns -1, sets mp->error and leaves no allocated handles behind.
 * Previous results are released first, so this can be called repeatedly. */
int http_multipart_parse (http_multipart_t *mp, int content_type_h, int body_h);

int http_multipart_count (http_multipart_t *mp);

/* Return the index of the first part with the given field name, or -1. */
int http_multipart_find (http_multipart_t *mp, const char *name);

/* Copy the four handles of part index into *out. Returns 0 on success, -1 on
 * an invalid index or argument. Ownership stays with mp. */
int http_multipart_part_at (http_multipart_t *mp, int index,
			    http_multipart_part_t *out);

/* Convenience wrapper: read Content-Type and body from a parsed request. */
int http_server_parse_multipart (http_parser_t *req, http_multipart_t *mp);

const char *http_multipart_error_string (http_multipart_error_t error);

typedef enum {
	ROUTE_TYPE_FILE,
	ROUTE_TYPE_JSON,
	ROUTE_TYPE_TEXT,
	ROUTE_TYPE_ECHO
} route_type_t;

typedef struct {
	route_type_t type;
	int target; // string handle (filename or content)
} http_route_t;

/**
 * @brief Load server configuration from an HDF node.
 * @param h HDF node handle (the (server ...) list).
 * @return Configuration struct.
 */
http_server_config_t http_server_config_load (int h);

/**
 * @brief Free server configuration.
 */
void http_server_config_free (http_server_config_t *conf);

/**
 * @brief Start the HTTP server with the given configuration.
 * This function blocks.
 */
void http_server_run (http_server_config_t *conf);

#endif
