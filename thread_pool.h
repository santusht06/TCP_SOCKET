#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include <pthread.h>
#include <stddef.h>

/**
 * Thread Pool Implementation with POSIX Threads
 * Supports concurrent task execution with mutex and condition variable synchronization
 */

typedef void (*task_function_t)(void *arg);

typedef struct {
    task_function_t function;
    void *argument;
} task_t;

typedef struct {
    pthread_t *threads;
    task_t *task_queue;
    int queue_size;
    int queue_capacity;
    int queue_head;
    int queue_tail;
    
    pthread_mutex_t queue_mutex;
    pthread_cond_t task_available;  // Condition variable: signals when task is available
    
    int num_threads;
    int shutdown;
    int active_tasks;
    
    // Load balancing
    int round_robin_index;
    pthread_mutex_t rb_mutex;
} thread_pool_t;

/**
 * Create a thread pool with specified number of worker threads
 */
thread_pool_t* thread_pool_create(int num_threads, int queue_capacity);

/**
 * Add a task to the thread pool queue
 * Returns 0 on success, -1 on failure
 */
int thread_pool_add_task(thread_pool_t *pool, task_function_t function, void *arg);

/**
 * Get next thread using round-robin load balancing
 */
int thread_pool_round_robin(thread_pool_t *pool);

/**
 * Wait for all tasks to complete
 */
int thread_pool_wait(thread_pool_t *pool);

/**
 * Shutdown the thread pool and free resources
 */
int thread_pool_shutdown(thread_pool_t *pool);

/**
 * Get current number of active tasks
 */
int thread_pool_get_active_tasks(thread_pool_t *pool);

#endif
