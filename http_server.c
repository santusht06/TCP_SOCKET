#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <pthread.h>
#include <signal.h>

#include "socketutils.h"
#include "http_parser.h"
#include "thread_pool.h"

/**
 * HTTP/1.1 Web Server MVP
 * Features:
 * - RFC 7230-7235 compliant HTTP parsing
 * - POSIX thread pool for concurrent connections
 * - Mutex and semaphore synchronization
 * - Round-robin load balancing
 * - Support for 100+ simultaneous connections
 * - Proper error handling and graceful shutdown
 */

#define SERVER_PORT 8080
#define MAX_THREADS 10
#define QUEUE_SIZE 100
#define MAX_CONNECTIONS 100
#define BUFFER_SIZE 8192

typedef struct {
    int client_fd;
    struct sockaddr_in client_addr;
    char *request_buffer;
    int request_size;
} client_task_t;

typedef struct {
    int server_fd;
    thread_pool_t *pool;
    pthread_mutex_t stats_mutex;
    int total_requests;
    int total_connections;
    time_t start_time;
} server_context_t;

// Global server context for signal handling
server_context_t *g_server_ctx = NULL;

/**
 * Statistics tracking
 */
void print_stats(server_context_t *ctx) {
    pthread_mutex_lock(&ctx->stats_mutex);
    
    time_t current_time = time(NULL);
    int uptime = current_time - ctx->start_time;
    
    printf("\n=== Server Statistics ===\n");
    printf("Uptime: %d seconds\n", uptime);
    printf("Total Connections: %d\n", ctx->total_connections);
    printf("Total Requests: %d\n", ctx->total_requests);
    printf("Active Threads: %d\n", thread_pool_get_active_tasks(ctx->pool));
    printf("========================\n\n");
    
    pthread_mutex_unlock(&ctx->stats_mutex);
}

/**
 * Handle HTTP request from client
 */
void handle_client_request(void *arg) {
    client_task_t *task = (client_task_t *)arg;
    if (!task) return;

    http_request_t *request = http_parse_request(task->request_buffer, task->request_size);
    
    if (!request || !request->is_valid) {
        // Send bad request response
        int response_len = 0;
        char *response = http_generate_response(400, "text/plain", 
            "Bad Request: Invalid HTTP request", &response_len);
        
        if (response) {
            send(task->client_fd, response, response_len, 0);
            free(response);
        }
    } else {
        // Build response based on request
        char response_body[2048];
        int status_code = 200;
        const char *content_type = "text/html";

        if (strcmp(request->url, "/") == 0) {
            snprintf(response_body, sizeof(response_body),
                "<html><body><h1>HTTP/1.1 Server MVP</h1>"
                "<p>Method: %s</p>"
                "<p>Path: %s</p>"
                "<p>HTTP Version: %s</p>"
                "<p>Headers: %d</p>"
                "</body></html>",
                http_method_to_string(request->method),
                request->url,
                request->version == HTTP_11 ? "1.1" : "1.0",
                request->header_count);
        } else if (strcmp(request->url, "/api/health") == 0) {
            snprintf(response_body, sizeof(response_body),
                "{\"status\":\"healthy\",\"timestamp\":%ld}",
                time(NULL));
            content_type = "application/json";
        } else if (strcmp(request->url, "/api/echo") == 0) {
            if (request->method == HTTP_POST && request->body) {
                snprintf(response_body, sizeof(response_body),
                    "{\"echo\":\"%s\"}", request->body);
            } else {
                snprintf(response_body, sizeof(response_body),
                    "{\"message\":\"Echo endpoint - send POST request with data\"}");
            }
            content_type = "application/json";
        } else {
            status_code = 404;
            snprintf(response_body, sizeof(response_body),
                "<html><body><h1>404 Not Found</h1>"
                "<p>The requested URL '%s' was not found on this server.</p>"
                "</body></html>", request->url);
        }

        int response_len = 0;
        char *response = http_generate_response(status_code, content_type, 
            response_body, &response_len);
        
        if (response) {
            send(task->client_fd, response, response_len, 0);
            free(response);
        }

        // Log request
        printf("[%s] %s %s HTTP/%s - Status %d - Client: %s:%d\n",
            request->method == HTTP_GET ? "GET" : 
            request->method == HTTP_POST ? "POST" : "OTHER",
            http_method_to_string(request->method),
            request->url,
            request->version == HTTP_11 ? "1.1" : "1.0",
            status_code,
            inet_ntoa(((client_task_t *)arg)->client_addr.sin_addr),
            ntohs(((client_task_t *)arg)->client_addr.sin_port));
    }

    http_free_request(request);
    
    // Clean up
    close(task->client_fd);
    if (task->request_buffer) free(task->request_buffer);
    free(task);
}

/**
 * Accept client connections and queue them for processing
 */
void* accept_connections(void *arg) {
    server_context_t *ctx = (server_context_t *)arg;
    struct sockaddr_in client_addr;
    socklen_t client_addr_len = sizeof(client_addr);

    while (1) {
        int client_fd = accept(ctx->server_fd, 
                               (struct sockaddr *)&client_addr, 
                               &client_addr_len);
        
        if (client_fd < 0) {
            perror("Accept failed");
            break;
        }

        // Allocate client task
        client_task_t *task = (client_task_t *)malloc(sizeof(client_task_t));
        if (!task) {
            close(client_fd);
            continue;
        }

        task->client_fd = client_fd;
        task->client_addr = client_addr;
        task->request_buffer = (char *)malloc(BUFFER_SIZE);
        if (!task->request_buffer) {
            free(task);
            close(client_fd);
            continue;
        }

        // Set socket timeout (5 seconds)
        struct timeval tv;
        tv.tv_sec = 5;
        tv.tv_usec = 0;
        setsockopt(client_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

        // Receive HTTP request
        ssize_t bytes_received = recv(client_fd, task->request_buffer, 
                                      BUFFER_SIZE - 1, 0);
        
        if (bytes_received <= 0) {
            free(task->request_buffer);
            free(task);
            close(client_fd);
            continue;
        }

        task->request_size = (int)bytes_received;
        task->request_buffer[bytes_received] = '\0';

        // Update statistics
        pthread_mutex_lock(&ctx->stats_mutex);
        ctx->total_connections++;
        ctx->total_requests++;
        pthread_mutex_unlock(&ctx->stats_mutex);

        // Add task to thread pool using round-robin load balancing
        if (thread_pool_add_task(ctx->pool, handle_client_request, task) != 0) {
            fprintf(stderr, "Failed to add task to thread pool\n");
            free(task->request_buffer);
            free(task);
            close(client_fd);
        }
    }

    return NULL;
}

/**
 * Signal handler for graceful shutdown
 */
void signal_handler(int sig) {
    if (sig == SIGINT && g_server_ctx) {
        printf("\n\nShutting down server gracefully...\n");
        print_stats(g_server_ctx);
        close(g_server_ctx->server_fd);
        exit(0);
    }
}

/**
 * Main server function
 */
int main(void) {
    printf("=== HTTP/1.1 Web Server MVP ===\n");
    printf("Starting on port %d...\n", SERVER_PORT);

    // Create socket
    int server_fd = createTCPIpv4Socket();
    if (server_fd < 0) {
        fprintf(stderr, "Failed to create socket\n");
        return 1;
    }

    // Set socket options (reuse address)
    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(server_fd);
        return 1;
    }

    // Bind socket
    struct sockaddr_in server_addr = createIPv4Address(NULL, SERVER_PORT);
    if (bind(server_fd, (const struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Bind failed");
        close(server_fd);
        return 1;
    }

    // Listen for connections
    if (listen(server_fd, MAX_CONNECTIONS) < 0) {
        perror("Listen failed");
        close(server_fd);
        return 1;
    }

    printf("Server listening on port %d (Max %d connections, %d threads)\n", 
           SERVER_PORT, MAX_CONNECTIONS, MAX_THREADS);

    // Create thread pool
    thread_pool_t *pool = thread_pool_create(MAX_THREADS, QUEUE_SIZE);
    if (!pool) {
        fprintf(stderr, "Failed to create thread pool\n");
        close(server_fd);
        return 1;
    }

    // Initialize server context
    server_context_t server_ctx;
    memset(&server_ctx, 0, sizeof(server_ctx));
    server_ctx.server_fd = server_fd;
    server_ctx.pool = pool;
    server_ctx.start_time = time(NULL);
    pthread_mutex_init(&server_ctx.stats_mutex, NULL);
    
    g_server_ctx = &server_ctx;

    // Set up signal handler for graceful shutdown
    signal(SIGINT, signal_handler);

    // Create acceptance thread
    pthread_t accept_thread;
    if (pthread_create(&accept_thread, NULL, accept_connections, &server_ctx) != 0) {
        fprintf(stderr, "Failed to create accept thread\n");
        thread_pool_shutdown(pool);
        close(server_fd);
        return 1;
    }

    // Statistics printing thread
    while (1) {
        sleep(10);
        print_stats(&server_ctx);
    }

    // Cleanup (unreachable in normal execution)
    pthread_join(accept_thread, NULL);
    thread_pool_shutdown(pool);
    close(server_fd);
    pthread_mutex_destroy(&server_ctx.stats_mutex);

    return 0;
}
