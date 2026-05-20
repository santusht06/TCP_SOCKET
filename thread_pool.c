#include "thread_pool.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/**
 * Worker thread function
 */
void* thread_pool_worker(void *arg) {
    thread_pool_t *pool = (thread_pool_t *)arg;

    while (1) {
        pthread_mutex_lock(&pool->queue_mutex);
        
        // Wait for a task to become available or shutdown signal
        while (pool->queue_head == pool->queue_tail && !pool->shutdown) {
            pthread_cond_wait(&pool->task_available, &pool->queue_mutex);
        }
        
        // Check if we're shutting down
        if (pool->shutdown && pool->queue_head == pool->queue_tail) {
            pthread_mutex_unlock(&pool->queue_mutex);
            break;
        }

        // Get task from queue
        task_t task = pool->task_queue[pool->queue_head];
        pool->queue_head = (pool->queue_head + 1) % pool->queue_capacity;
        pool->active_tasks++;
        
        pthread_mutex_unlock(&pool->queue_mutex);

        // Execute task (outside of lock)
        if (task.function) {
            task.function(task.argument);
        }

        pthread_mutex_lock(&pool->queue_mutex);
        pool->active_tasks--;
        pthread_mutex_unlock(&pool->queue_mutex);
    }

    return NULL;
}

thread_pool_t* thread_pool_create(int num_threads, int queue_capacity) {
    if (num_threads <= 0 || queue_capacity <= 0) {
        return NULL;
    }

    thread_pool_t *pool = (thread_pool_t *)malloc(sizeof(thread_pool_t));
    if (!pool) return NULL;

    pool->num_threads = num_threads;
    pool->queue_capacity = queue_capacity;
    pool->queue_head = 0;
    pool->queue_tail = 0;
    pool->shutdown = 0;
    pool->active_tasks = 0;
    pool->round_robin_index = 0;

    // Allocate thread array
    pool->threads = (pthread_t *)malloc(sizeof(pthread_t) * num_threads);
    if (!pool->threads) {
        free(pool);
        return NULL;
    }

    // Allocate task queue
    pool->task_queue = (task_t *)malloc(sizeof(task_t) * queue_capacity);
    if (!pool->task_queue) {
        free(pool->threads);
        free(pool);
        return NULL;
    }

    // Initialize mutexes and condition variable
    if (pthread_mutex_init(&pool->queue_mutex, NULL) != 0 ||
        pthread_mutex_init(&pool->rb_mutex, NULL) != 0 ||
        pthread_cond_init(&pool->task_available, NULL) != 0) {
        free(pool->task_queue);
        free(pool->threads);
        free(pool);
        return NULL;
    }

    // Create worker threads
    for (int i = 0; i < num_threads; i++) {
        if (pthread_create(&pool->threads[i], NULL, thread_pool_worker, pool) != 0) {
            // Cleanup on failure
            pool->num_threads = i;
            thread_pool_shutdown(pool);
            return NULL;
        }
    }

    return pool;
}

int thread_pool_add_task(thread_pool_t *pool, task_function_t function, void *arg) {
    if (!pool || !function) return -1;

    pthread_mutex_lock(&pool->queue_mutex);

    // Check if queue is full
    int next_tail = (pool->queue_tail + 1) % pool->queue_capacity;
    if (next_tail == pool->queue_head) {
        pthread_mutex_unlock(&pool->queue_mutex);
        return -1;  // Queue is full
    }

    // Add task to queue
    pool->task_queue[pool->queue_tail].function = function;
    pool->task_queue[pool->queue_tail].argument = arg;
    pool->queue_tail = next_tail;

    pthread_mutex_unlock(&pool->queue_mutex);

    // Signal that a task is available
    pthread_cond_signal(&pool->task_available);

    return 0;
}

int thread_pool_round_robin(thread_pool_t *pool) {
    if (!pool) return -1;

    pthread_mutex_lock(&pool->rb_mutex);
    int thread_id = pool->round_robin_index;
    pool->round_robin_index = (pool->round_robin_index + 1) % pool->num_threads;
    pthread_mutex_unlock(&pool->rb_mutex);

    return thread_id;
}

int thread_pool_wait(thread_pool_t *pool) {
    if (!pool) return -1;

    while (1) {
        pthread_mutex_lock(&pool->queue_mutex);
        int is_empty = (pool->queue_head == pool->queue_tail) && (pool->active_tasks == 0);
        pthread_mutex_unlock(&pool->queue_mutex);

        if (is_empty) break;

        usleep(10000);  // Sleep for 10ms
    }

    return 0;
}

int thread_pool_shutdown(thread_pool_t *pool) {
    if (!pool) return -1;

    pthread_mutex_lock(&pool->queue_mutex);
    pool->shutdown = 1;
    pthread_mutex_unlock(&pool->queue_mutex);

    // Signal all threads to wake up and exit
    pthread_cond_broadcast(&pool->task_available);

    // Wait for all threads to complete
    for (int i = 0; i < pool->num_threads; i++) {
        pthread_join(pool->threads[i], NULL);
    }

    // Free resources
    pthread_mutex_destroy(&pool->queue_mutex);
    pthread_mutex_destroy(&pool->rb_mutex);
    pthread_cond_destroy(&pool->task_available);
    free(pool->threads);
    free(pool->task_queue);
    free(pool);

    return 0;
}

int thread_pool_get_active_tasks(thread_pool_t *pool) {
    if (!pool) return -1;

    pthread_mutex_lock(&pool->queue_mutex);
    int active = pool->active_tasks;
    pthread_mutex_unlock(&pool->queue_mutex);

    return active;
}
