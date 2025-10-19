// Buffer cache.
//
// The buffer cache is a linked list of buf structures holding
// cached copies of disk block contents.  Caching disk blocks
// in memory reduces the number of disk reads and also provides
// a synchronization point for disk blocks used by multiple processes.
//
// Interface:
// * To get a buffer for a particular disk block, call bread.
// * After changing buffer data, call bwrite to write it to disk.
// * When done with the buffer, call brelse.
// * Do not use the buffer after calling brelse.
// * Only one process at a time can use a buffer,
//     so do not keep them longer than necessary.


#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"
#include "buf.h"

#define NBUCKETS 13

struct {
  struct spinlock bcache_lock[NBUCKETS];
  struct buf buf[NBUF];

  // Hash buckets for buffer cache
  // Each bucket has its own linked list and lock
  struct buf hashbucket[NBUCKETS];
} bcache;

// Hash function to map (dev, blockno) to bucket index
static uint
hash(uint dev, uint blockno)
{
  return (dev + blockno) % NBUCKETS;
}

void
binit(void)
{
  struct buf *b;
  int i;

  // Initialize all bucket locks
  for(i = 0; i < NBUCKETS; i++){
    initlock(&bcache.bcache_lock[i], "bcache");
    // Initialize each bucket as empty circular list
    bcache.hashbucket[i].prev = &bcache.hashbucket[i];
    bcache.hashbucket[i].next = &bcache.hashbucket[i];
  }

  // Initialize all buffers and put them in bucket 0 initially
  for(b = bcache.buf; b < bcache.buf+NBUF; b++){
    initsleeplock(&b->lock, "buffer");
    b->next = bcache.hashbucket[0].next;
    b->prev = &bcache.hashbucket[0];
    bcache.hashbucket[0].next->prev = b;
    bcache.hashbucket[0].next = b;
  }
}

// Look through buffer cache for block on device dev.
// If not found, allocate a buffer.
// In either case, return locked buffer.
static struct buf*
bget(uint dev, uint blockno)
{
  struct buf *b;
  uint bucket = hash(dev, blockno);

  acquire(&bcache.bcache_lock[bucket]);

  // Is the block already cached?
  for(b = bcache.hashbucket[bucket].next; b != &bcache.hashbucket[bucket]; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      release(&bcache.bcache_lock[bucket]);
      acquiresleep(&b->lock);
      return b;
    }
  }

  // Not cached in this bucket.
  // First, look for unused buffer in target bucket
  for(b = bcache.hashbucket[bucket].next; b != &bcache.hashbucket[bucket]; b = b->next){
    if(b->refcnt == 0) {
      b->dev = dev;
      b->blockno = blockno;
      b->valid = 0;
      b->refcnt = 1;
      release(&bcache.bcache_lock[bucket]);
      acquiresleep(&b->lock);
      return b;
    }
  }
  release(&bcache.bcache_lock[bucket]);
  
  // Search all buckets for a free buffer
  for(int i = 0; i < NBUCKETS; i++){
    acquire(&bcache.bcache_lock[i]);
    for(b = bcache.hashbucket[i].next; b != &bcache.hashbucket[i]; b = b->next){
      if(b->refcnt == 0) {
        // Found a free buffer in bucket i
        // Remove it from bucket i
        b->next->prev = b->prev;
        b->prev->next = b->next;
        release(&bcache.bcache_lock[i]);
        
        // Add it to target bucket
        acquire(&bcache.bcache_lock[bucket]);
        // Double check the block is not already cached
        struct buf *bb;
        for(bb = bcache.hashbucket[bucket].next; bb != &bcache.hashbucket[bucket]; bb = bb->next){
          if(bb->dev == dev && bb->blockno == blockno){
            bb->refcnt++;
            release(&bcache.bcache_lock[bucket]);
            // Put the free buffer back
            acquire(&bcache.bcache_lock[i]);
            b->next = bcache.hashbucket[i].next;
            b->prev = &bcache.hashbucket[i];
            bcache.hashbucket[i].next->prev = b;
            bcache.hashbucket[i].next = b;
            release(&bcache.bcache_lock[i]);
            acquiresleep(&bb->lock);
            return bb;
          }
        }
        b->dev = dev;
        b->blockno = blockno;
        b->valid = 0;
        b->refcnt = 1;
        b->next = bcache.hashbucket[bucket].next;
        b->prev = &bcache.hashbucket[bucket];
        bcache.hashbucket[bucket].next->prev = b;
        bcache.hashbucket[bucket].next = b;
        release(&bcache.bcache_lock[bucket]);
        
        acquiresleep(&b->lock);
        return b;
      }
    }
    release(&bcache.bcache_lock[i]);
  }
  
  panic("bget: no buffers");
}

// Return a locked buf with the contents of the indicated block.
struct buf*
bread(uint dev, uint blockno)
{
  struct buf *b;

  b = bget(dev, blockno);
  if(!b->valid) {
    virtio_disk_rw(b, 0);
    b->valid = 1;
  }
  return b;
}

// Write b's contents to disk.  Must be locked.
void
bwrite(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("bwrite");
  virtio_disk_rw(b, 1);
}

// Release a locked buffer.
// Move to the head of the most-recently-used list.
void
brelse(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("brelse");

  releasesleep(&b->lock);

  uint bucket = hash(b->dev, b->blockno);
  acquire(&bcache.bcache_lock[bucket]);
  b->refcnt--;
  if (b->refcnt == 0) {
    // no one is waiting for it.
    // Move to head of current bucket (MRU position)
    b->next->prev = b->prev;
    b->prev->next = b->next;
    b->next = bcache.hashbucket[bucket].next;
    b->prev = &bcache.hashbucket[bucket];
    bcache.hashbucket[bucket].next->prev = b;
    bcache.hashbucket[bucket].next = b;
  }
  
  release(&bcache.bcache_lock[bucket]);
}

void
bpin(struct buf *b) {
  uint bucket = hash(b->dev, b->blockno);
  acquire(&bcache.bcache_lock[bucket]);
  b->refcnt++;
  release(&bcache.bcache_lock[bucket]);
}

void
bunpin(struct buf *b) {
  uint bucket = hash(b->dev, b->blockno);
  acquire(&bcache.bcache_lock[bucket]);
  b->refcnt--;
  release(&bcache.bcache_lock[bucket]);
}


