#ifndef RINGBUF_H
#define RINGBUF_H

#include <stdint.h>
#include <stdbool.h>

//RINGBUF_SIZE must be a power of two
#define RINGBUF_SIZE 256u

typedef struct {
    volatile uint8_t buf[RINGBUF_SIZE];             /* the storage */
    volatile uint32_t head;                /* next write index (producer only) */
    volatile uint32_t tail;                /* next read index (consumer only)  */
} ringbuf_t;

// sets head and tail to 0
void ringbuf_init(ringbuf_t *rb);
// Adds one byte return false if full
bool ringbuf_put(ringbuf_t *rb,  uint8_t byte);
// Removes one byte return false if empty
bool ringbuf_get(ringbuf_t *rb,  uint8_t *out);
// Returns if empty
bool ringbuf_is_empty(const ringbuf_t *rb);
#endif