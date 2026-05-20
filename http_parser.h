#ifndef HTTP_PARSER_H
#define HTTP_PARSER_H

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/**
 * RFC 7230-7235 compliant HTTP request parser
 * Supports HTTP/1.1 methods: GET, POST, PUT, DELETE, HEAD, OPTIONS
 */

#define HTTP_MAX_REQUEST_SIZE 8192
#define HTTP_MAX_HEADERS 32
#define HTTP_MAX_URL_LENGTH 2048
#define HTTP_MAX_HEADER_VALUE 4096

typedef enum {
    HTTP_GET,
    HTTP_POST,
    HTTP_PUT,
    HTTP_DELETE,
    HTTP_HEAD,
    HTTP_OPTIONS,
    HTTP_UNKNOWN
} http_method_t;

typedef enum {
    HTTP_11,
    HTTP_10,
    HTTP_UNKNOWN_VERSION
} http_version_t;

typedef struct {
    char name[256];
    char value[HTTP_MAX_HEADER_VALUE];
} http_header_t;

typedef struct {
    http_method_t method;
    char url[HTTP_MAX_URL_LENGTH];
    http_version_t version;
    http_header_t headers[HTTP_MAX_HEADERS];
    int header_count;
    char *body;
    int body_length;
    int is_valid;
} http_request_t;

/**
 * Parse HTTP request from raw buffer
 * Returns parsed request structure
 */
http_request_t* http_parse_request(const char *buffer, int buffer_len);

/**
 * Generate HTTP response
 */
char* http_generate_response(int status_code, const char *content_type, 
                             const char *body, int *response_len);

/**
 * Get string representation of HTTP method
 */
const char* http_method_to_string(http_method_t method);

/**
 * Free allocated HTTP request
 */
void http_free_request(http_request_t *req);

#endif
