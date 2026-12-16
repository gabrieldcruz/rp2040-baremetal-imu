#include "ringbuf.h"

#define RINGBUF_MASK (RINGBUF_SIZE - 1u)   /* 256 - 1 = 255 = 0xFF: wrap mask */

void ringbuf_init(ringbuf_t *rb)
{
    rb -> head = 0;
    rb -> tail = 0;
}

bool ringbuf_is_empty(const ringbuf_t *rb)
{
    return rb -> head == rb -> tail;
}

bool ringbuf_put(ringbuf_t *rb,  uint8_t byte)
{
    uint32_t next = (rb->head + 1u) & RINGBUF_MASK;
    if (next == (rb->tail)) {
        return false;
    }
    rb->buf[rb->head]= byte;
    rb->head = next;
    return true;
}
bool ringbuf_get(ringbuf_t *rb,  uint8_t *out)
{
    if(rb->head == rb-> tail){
        return false;
    }
    *out = rb->buf[rb->tail];
    rb->tail = (rb->tail + 1u) & RINGBUF_MASK;
    return true;
}