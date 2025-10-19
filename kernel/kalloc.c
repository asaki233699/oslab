// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

// Per-CPU free lists to reduce lock contention.
struct {
  struct spinlock lock;
  struct run *freelist;
} kmem[NCPU];

void
kinit()
{
  // initialize per-CPU locks
  for(int i = 0; i < NCPU; i++){
    initlock(&kmem[i].lock, "kmem");
    kmem[i].freelist = 0;
  }
  freerange(end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  // Distribute pages across all CPUs in round-robin to pre-fill per-CPU lists.
  char *p = (char*)PGROUNDUP((uint64)pa_start);
  int cpu_index = 0;
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE){
    // mimic kfree's junk fill for dangling ref detection
    memset(p, 1, PGSIZE);
    struct run *r = (struct run*)p;
    int target = cpu_index % NCPU;
    acquire(&kmem[target].lock);
    r->next = kmem[target].freelist;
    kmem[target].freelist = r;
    release(&kmem[target].lock);
    cpu_index++;
  }
}

// Free the page of physical memory pointed at by v,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  // Free into current CPU's freelist. Keep interrupts disabled while using cpuid
  // and the derived index to ensure consistency with the chosen list.
  push_off();
  int id = cpuid();
  acquire(&kmem[id].lock);
  r->next = kmem[id].freelist;
  kmem[id].freelist = r;
  release(&kmem[id].lock);
  pop_off();
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r = 0;

  // Prefer local CPU's freelist; if empty, steal from others.
  push_off();
  int id = cpuid();

  // Try local first
  acquire(&kmem[id].lock);
  r = kmem[id].freelist;
  if(r)
    kmem[id].freelist = r->next;
  release(&kmem[id].lock);

  // Steal from other CPUs if needed
  if(r == 0){
    for(int i = 1; i < NCPU && r == 0; i++){
      int victim = (id + i) % NCPU;
      acquire(&kmem[victim].lock);
      if(kmem[victim].freelist){
        r = kmem[victim].freelist;
        kmem[victim].freelist = r->next;
      }
      release(&kmem[victim].lock);
    }
  }

  pop_off();

  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}
