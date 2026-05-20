#include "http_parser.h"

/**
 * RFC 7230-7235 compliant HTTP parser implementation
 */

http_method_t parse_method(const char *method_str) {
    if (strncmp(method_str, "GET", 3) == 0) return HTTP_GET;
    if (strncmp(method_str, "POST", 4) == 0) return HTTP_POST;
    if (strncmp(method_str, "PUT", 3) == 0) return HTTP_PUT;
    if (strncmp(method_str, "DELETE", 6) == 0) return HTTP_DELETE;
    if (strncmp(method_str, "HEAD", 4) == 0) return HTTP_HEAD;
    if (strncmp(method_str, "OPTIONS", 7) == 0) return HTTP_OPTIONS;
    return HTTP_UNKNOWN;
}

http_version_t parse_version(const char *version_str) {
    if (strncmp(version_str, "HTTP/1.1", 8) == 0) return HTTP_11;
    if (strncmp(version_str, "HTTP/1.0", 8) == 0) return HTTP_10;
    return HTTP_UNKNOWN_VERSION;
}

http_request_t* http_parse_request(const char *buffer, int buffer_len) {
    http_request_t *req = (http_request_t *)malloc(sizeof(http_request_t));
    if (!req) return NULL;

    memset(req, 0, sizeof(http_request_t));
    req->is_valid = 0;
    req->header_count = 0;

    if (!buffer || buffer_len <= 0) {
        return req;
    }

    char *buffer_copy = (char *)malloc(buffer_len + 1);
    if (!buffer_copy) {
        free(req);
        return NULL;
    }
    memcpy(buffer_copy, buffer, buffer_len);
    buffer_copy[buffer_len] = '\0';

    // Parse request line (RFC 7230 Section 3.1)
    char *line_end = strchr(buffer_copy, '\r');
    if (!line_end || *(line_end + 1) != '\n') {
        line_end = strchr(buffer_copy, '\n');
        if (!line_end) {
            free(buffer_copy);
            return req;
        }
    }

    int line_len = line_end - buffer_copy;
    char request_line[HTTP_MAX_URL_LENGTH];
    strncpy(request_line, buffer_copy, line_len);
    request_line[line_len] = '\0';

    // Parse method, URL, and version
    char *saveptr = NULL;
    char method_str[16], url_str[HTTP_MAX_URL_LENGTH], version_str[16];
    
    char *method_token = strtok_r(request_line, " ", &saveptr);
    if (!method_token) {
        free(buffer_copy);
        return req;
    }
    strncpy(method_str, method_token, sizeof(method_str) - 1);

    char *url_token = strtok_r(NULL, " ", &saveptr);
    if (!url_token) {
        free(buffer_copy);
        return req;
    }
    strncpy(url_str, url_token, sizeof(url_str) - 1);

    char *version_token = strtok_r(NULL, " ", &saveptr);
    if (!version_token) {
        free(buffer_copy);
        return req;
    }
    strncpy(version_str, version_token, sizeof(version_str) - 1);

    req->method = parse_method(method_str);
    req->version = parse_version(version_str);
    strncpy(req->url, url_str, sizeof(req->url) - 1);

    // Parse headers (RFC 7230 Section 3.2)
    char *headers_start = line_end;
    if (*headers_start == '\r') headers_start += 2;
    else if (*headers_start == '\n') headers_start += 1;

    while (*headers_start && req->header_count < HTTP_MAX_HEADERS) {
        char *header_end = strchr(headers_start, '\r');
        if (!header_end) {
            header_end = strchr(headers_start, '\n');
            if (!header_end) break;
        }

        int header_len = header_end - headers_start;
        if (header_len == 0) {
            // Empty line signals end of headers
            char *body_start = header_end;
            if (*body_start == '\r') body_start += 2;
            else if (*body_start == '\n') body_start += 1;

            int body_len = buffer_len - (body_start - buffer_copy);
            if (body_len > 0) {
                req->body = (char *)malloc(body_len + 1);
                if (req->body) {
                    memcpy(req->body, body_start, body_len);
                    req->body[body_len] = '\0';
                    req->body_length = body_len;
                }
            }
            break;
        }

        char header_line[HTTP_MAX_HEADER_VALUE * 2];
        strncpy(header_line, headers_start, header_len);
        header_line[header_len] = '\0';

        char *colon = strchr(header_line, ':');
        if (colon) {
            int name_len = colon - header_line;
            strncpy(req->headers[req->header_count].name, header_line, name_len);
            req->headers[req->header_count].name[name_len] = '\0';

            char *value_start = colon + 1;
            while (*value_start == ' ' || *value_start == '\t') value_start++;

            strncpy(req->headers[req->header_count].value, value_start, 
                   sizeof(req->headers[req->header_count].value) - 1);
            req->header_count++;
        }

        headers_start = header_end;
        if (*headers_start == '\r') headers_start += 2;
        else if (*headers_start == '\n') headers_start += 1;
    }

    req->is_valid = (req->method != HTTP_UNKNOWN && req->version != HTTP_UNKNOWN_VERSION) ? 1 : 0;
    
    free(buffer_copy);
    return req;
}

char* http_generate_response(int status_code, const char *content_type, 
                             const char *body, int *response_len) {
    const char *status_message = "OK";
    
    switch (status_code) {
        case 200: status_message = "OK"; break;
        case 201: status_message = "Created"; break;
        case 204: status_message = "No Content"; break;
        case 301: status_message = "Moved Permanently"; break;
        case 302: status_message = "Found"; break;
        case 304: status_message = "Not Modified"; break;
        case 400: status_message = "Bad Request"; break;
        case 401: status_message = "Unauthorized"; break;
        case 403: status_message = "Forbidden"; break;
        case 404: status_message = "Not Found"; break;
        case 500: status_message = "Internal Server Error"; break;
        case 501: status_message = "Not Implemented"; break;
        case 503: status_message = "Service Unavailable"; break;
        default: status_message = "Unknown"; break;
    }

    int body_len = body ? strlen(body) : 0;
    int response_size = 512 + body_len;
    char *response = (char *)malloc(response_size);
    
    if (!response) return NULL;

    int offset = snprintf(response, response_size,
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %d\r\n"
        "Connection: keep-alive\r\n"
        "Server: HTTP-Server-MVP/1.0\r\n"
        "\r\n",
        status_code, status_message, content_type ? content_type : "text/plain", body_len);

    if (body && body_len > 0) {
        strncat(response, body, body_len);
        offset += body_len;
    }

    if (response_len) {
        *response_len = offset;
    }

    return response;
}

const char* http_method_to_string(http_method_t method) {
    switch (method) {
        case HTTP_GET: return "GET";
        case HTTP_POST: return "POST";
        case HTTP_PUT: return "PUT";
        case HTTP_DELETE: return "DELETE";
        case HTTP_HEAD: return "HEAD";
        case HTTP_OPTIONS: return "OPTIONS";
        default: return "UNKNOWN";
    }
}

void http_free_request(http_request_t *req) {
    if (req) {
        if (req->body) free(req->body);
        free(req);
    }
}
