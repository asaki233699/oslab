#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
extern struct proc proc[NPROC];

uint64 sys_exit(void) {
  int n;
  if (argint(0, &n) < 0) return -1;
  exit(n);
  return 0;  // not reached
}

uint64 sys_getpid(void) { return myproc()->pid; }

uint64 sys_fork(void) { return fork(); }

uint64 sys_wait(void) {
  uint64 p;
  int flags;

  if (argaddr(0, &p) < 0) return -1;
  if (argint(1,&flags)<0) return -1;
  return wait(p,flags);
}

uint64 sys_sbrk(void) {
  int addr;
  int n;

  if (argint(0, &n) < 0) return -1;
  addr = myproc()->sz;
  if (growproc(n) < 0) return -1;
  return addr;
}

uint64 sys_sleep(void) {
  int n;
  uint ticks0;

  if (argint(0, &n) < 0) return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while (ticks - ticks0 < n) {
    if (myproc()->killed) {
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64 sys_kill(void) {
  int pid;

  if (argint(0, &pid) < 0) return -1;
  return kill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64 sys_uptime(void) {
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

uint64 sys_rename(void) {
  char name[16];
  int len = argstr(0, name, MAXPATH);
  if (len < 0) {
    return -1;
  }
  struct proc *p = myproc();
  memmove(p->name, name, len);
  p->name[len] = '\0';
  return 0;
}

uint64 sys_yield(void){
  struct proc *current_proc = myproc();
  
  // 打印内核线程上下文保存地址范围
  exit_info("Save the context of the process to the memory region from address %p to %p\n", &current_proc->context, (char*)&current_proc->context + sizeof(struct context));
  
  // 打印当前进程的pid和用户态PC值
  exit_info("Current running process pid is %d and user pc is %p\n", current_proc->pid, current_proc->trapframe->epc);

  struct proc *start_proc = current_proc;
  struct proc *next_proc = current_proc;
  int found = 0;
  do{// 获取下一个进程（环形遍历）
    next_proc++;
    if (next_proc>=&proc[NPROC]){
      next_proc = proc; // 回到进程表开头
    }
    // 如果回到起始进程，说明遍历了一圈
    if (next_proc == start_proc) {
    break;
    }
    // 尝试获取进程锁
    acquire(&next_proc->lock);
    if (next_proc->state == RUNNABLE) {
      exit_info("Next runnable process pid is %d and user pc is %p\n", next_proc->pid, next_proc->trapframe->epc);
      found = 1;
      release(&next_proc->lock);
      break;
    }
    release(&next_proc->lock);
  } while (next_proc != start_proc);

  if (!found) {
    exit_info("没有找到可运行的进程\n");
  }
  // 调用yield函数挂起当前进程
  yield();
  return 0;
}