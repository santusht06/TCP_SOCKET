#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include "socketutils.h"

/**
 * HTTP Client for testing the MVP server
 * Supports sending GET and POST requests
 */

#define SERVER_HOST "127.0.0.1"
#define SERVER_PORT 8080
#define BUFFER_SIZE 8192

void print_usage(const char *program) {
    printf("Usage: %s [OPTIONS]\n", program);
    printf("Options:\n");
    printf("  -m METHOD  HTTP method (GET, POST) - default: GET\n");
    printf("  -p PATH    Request path - default: /\n");
    printf("  -d DATA    POST data\n");
    printf("  -h         Show this help\n");
    printf("\nExamples:\n");
    printf("  %s -m GET -p /\n", program);
    printf("  %s -m GET -p /api/health\n", program);
    printf("  %s -m POST -p /api/echo -d 'Hello Server'\n", program);
}

int main(int argc, char *argv[]) {
    char method[16] = "GET";
    char path[256] = "/";
    char data[1024] = "";
    int use_post_data = 0;

    // Parse arguments
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-m") == 0 && i + 1 < argc) {
            strncpy(method, argv[++i], sizeof(method) - 1);
        } else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            strncpy(path, argv[++i], sizeof(path) - 1);
        } else if (strcmp(argv[i], "-d") == 0 && i + 1 < argc) {
            strncpy(data, argv[++i], sizeof(data) - 1);
            use_post_data = 1;
        } else if (strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
    }

    // Create socket
    int sock_fd = createTCPIpv4Socket();
    if (sock_fd < 0) {
        fprintf(stderr, "Failed to create socket\n");
        return 1;
    }

    // Connect to server
    struct sockaddr_in server_addr = createIPv4Address(SERVER_HOST, SERVER_PORT);
    if (connect(sock_fd, (const struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Connection failed");
        close(sock_fd);
        return 1;
    }

    printf("Connected to %s:%d\n", SERVER_HOST, SERVER_PORT);

    // Build HTTP request
    char request[2048];
    int request_len = 0;

    if (strcmp(method, "POST") == 0 && use_post_data) {
        request_len = snprintf(request, sizeof(request),
            "POST %s HTTP/1.1\r\n"
            "Host: %s:%d\r\n"
            "Content-Type: text/plain\r\n"
            "Content-Length: %lu\r\n"
            "Connection: close\r\n"
            "\r\n"
            "%s",
            path, SERVER_HOST, SERVER_PORT, strlen(data), data);
    } else {
        request_len = snprintf(request, sizeof(request),
            "GET %s HTTP/1.1\r\n"
            "Host: %s:%d\r\n"
            "Connection: close\r\n"
            "\r\n",
            path, SERVER_HOST, SERVER_PORT);
    }

    // Send request
    printf("\n--- Sending Request ---\n");
    printf("%s\n", request);

    ssize_t bytes_sent = send(sock_fd, request, request_len, 0);
    if (bytes_sent < 0) {
        perror("Send failed");
        close(sock_fd);
        return 1;
    }

    // Receive response
    printf("\n--- Response ---\n");
    char response_buffer[BUFFER_SIZE];
    ssize_t bytes_received;
    
    while ((bytes_received = recv(sock_fd, response_buffer, BUFFER_SIZE, 0)) > 0) {
        fwrite(response_buffer, 1, bytes_received, stdout);
    }

    printf("\n\n--- Connection Closed ---\n");

    close(sock_fd);
    return 0;
}
