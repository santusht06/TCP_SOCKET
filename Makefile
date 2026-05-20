CC = gcc
CFLAGS = -Wall -Wextra -std=c99 -pthread -g
LDFLAGS = -pthread

# Source files
SERVER_SRCS = http_server.c http_parser.c thread_pool.c socketutils.c
CLIENT_SRCS = http_client.c socketutils.c

# Object files
SERVER_OBJS = $(SERVER_SRCS:.c=.o)
CLIENT_OBJS = $(CLIENT_SRCS:.c=.o)

# Executables
SERVER_BIN = http_server
CLIENT_BIN = http_client

# Default target
all: $(SERVER_BIN) $(CLIENT_BIN)

# Build server
$(SERVER_BIN): $(SERVER_OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
	@echo "✓ Built $(SERVER_BIN)"

# Build client
$(CLIENT_BIN): $(CLIENT_OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
	@echo "✓ Built $(CLIENT_BIN)"

# Compile object files
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Run server
run-server: $(SERVER_BIN)
	@echo "Starting HTTP server on port 8080..."
	@./$(SERVER_BIN)

# Run client
run-client: $(CLIENT_BIN)
	@echo "Running HTTP client..."
	@./$(CLIENT_BIN)

# Test endpoints
test-root: $(CLIENT_BIN)
	@./$(CLIENT_BIN) -m GET -p /

test-health: $(CLIENT_BIN)
	@./$(CLIENT_BIN) -m GET -p /api/health

test-echo: $(CLIENT_BIN)
	@./$(CLIENT_BIN) -m POST -p /api/echo -d "Hello from HTTP/1.1 Client!"

test-notfound: $(CLIENT_BIN)
	@./$(CLIENT_BIN) -m GET -p /nonexistent

# Multiple concurrent requests test
test-concurrent: $(CLIENT_BIN)
	@echo "Testing concurrent requests..."
	@for i in {1..5}; do \
		./$(CLIENT_BIN) -m GET -p /api/health & \
	done
	@wait

# Stress test (generate multiple requests)
test-stress: $(CLIENT_BIN)
	@echo "Running stress test with 20 concurrent requests..."
	@for i in {1..20}; do \
		(./$(CLIENT_BIN) -m GET -p / > /dev/null 2>&1) & \
	done
	@wait
	@echo "Stress test completed"

# Clean
clean:
	@rm -f $(SERVER_OBJS) $(CLIENT_OBJS) $(SERVER_BIN) $(CLIENT_BIN)
	@echo "✓ Cleaned build artifacts"

# Help
help:
	@echo "Available targets:"
	@echo "  make all              - Build server and client"
	@echo "  make run-server       - Start HTTP server"
	@echo "  make run-client       - Run HTTP client"
	@echo "  make test-root        - Test root endpoint (/)"
	@echo "  make test-health      - Test health endpoint (/api/health)"
	@echo "  make test-echo        - Test echo endpoint with POST"
	@echo "  make test-notfound    - Test 404 error response"
	@echo "  make test-concurrent  - Test 5 concurrent requests"
	@echo "  make test-stress      - Stress test with 20 concurrent requests"
	@echo "  make clean            - Remove build artifacts"
	@echo "  make help             - Show this help"

.PHONY: all run-server run-client test-root test-health test-echo test-notfound test-concurrent test-stress clean help
