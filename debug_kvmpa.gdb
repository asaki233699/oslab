# GDB 调试脚本 - 用于调试 kvmpa 和页表相关问题
# 使用方法: make gdb 然后执行 source debug_kvmpa.gdb

# 连接到 QEMU (如果还没连接)
target remote localhost:26000
symbol-file kernel/kernel

# 定义调试函数
define debug_kvmpa
  printf "========================================\n"
  printf "kvmpa 调试信息\n"
  printf "========================================\n"
  printf "va = 0x%lx\n", va
  printf "va page aligned = 0x%lx\n", va & ~0xfff
  printf "\n进程信息:\n"
  set $p = myproc()
  if $p != 0
    printf "  pid = %d\n", $p->pid
    printf "  k_pagetable = %p\n", $p->k_pagetable
    printf "  kstack = 0x%lx\n", $p->kstack
    printf "  kstack_pa = 0x%lx\n", $p->kstack_pa
  else
    printf "  当前没有进程\n"
  end
  printf "\n页表信息:\n"
  printf "  kernel_pagetable = %p\n", kernel_pagetable
  printf "  使用的 pagetable = %p\n", pagetable
  printf "  当前 satp = 0x%lx\n", r_satp()
  printf "\n"
end

define debug_walk_result
  printf "walk 结果:\n"
  if pte == 0
    printf "  ERROR: pte 为 null!\n"
    printf "  地址 0x%lx 在页表中未找到映射\n", va
  else
    printf "  pte = %p\n", pte
    printf "  *pte = 0x%lx\n", *pte
    if (*pte & PTE_V) == 0
      printf "  ERROR: PTE_V 为 0，页表项无效!\n"
    else
      printf "  PTE_V = 1, 页表项有效\n"
      set $pa = PTE2PA(*pte)
      printf "  物理地址 = 0x%lx\n", $pa
      printf "  最终返回地址 = 0x%lx\n", $pa + (va % PGSIZE)
    end
    printf "  flags = 0x%lx\n", PTE_FLAGS(*pte)
  end
end

define debug_pagetable_switch
  printf "========================================\n"
  printf "页表切换调试信息\n"
  printf "========================================\n"
  printf "切换到进程 pid=%d\n", p->pid
  printf "  k_pagetable = %p\n", p->k_pagetable
  printf "  kstack = 0x%lx\n", p->kstack
  printf "切换前 satp = 0x%lx\n", r_satp()
  printf "切换后 satp = 0x%lx\n", MAKE_SATP(p->k_pagetable)
  printf "\n"
end

define debug_kerneltrap
  printf "========================================\n"
  printf "内核 trap 调试信息\n"
  printf "========================================\n"
  printf "scause = 0x%lx\n", scause
  printf "sepc = 0x%lx\n", sepc
  printf "stval = 0x%lx\n", r_stval()
  set $p = myproc()
  if $p != 0
    printf "当前进程: pid=%d\n", $p->pid
    printf "  k_pagetable = %p\n", $p->k_pagetable
    printf "  kstack = 0x%lx\n", $p->kstack
  else
    printf "当前没有进程运行\n"
  end
  printf "当前 satp = 0x%lx\n", r_satp()
  printf "\n调用栈:\n"
  bt
  printf "========================================\n"
end

# 设置断点
break kvmpa
commands
  silent
  debug_kvmpa
  continue
end

# 在 kvmpa 中 walk 之后检查结果
break vm.c:178
commands
  silent
  debug_walk_result
  continue
end

# 页表切换
break proc.c:458
commands
  silent
  debug_pagetable_switch
  continue
end

# kerneltrap 中的 panic
break kerneltrap
commands
  silent
  if (which_dev = devintr()) == 0
    debug_kerneltrap
  end
  continue
end

# panic 处
break panic
commands
  printf "\n========================================\n"
  printf "PANIC 触发!\n"
  printf "========================================\n"
  printf "panic 消息: "
  printf "%s", s
  printf "\n\n"
  printf "寄存器状态:\n"
  printf "  sepc = 0x%lx\n", r_sepc()
  printf "  stval = 0x%lx\n", r_stval()
  printf "  scause = 0x%lx\n", r_scause()
  printf "  satp = 0x%lx\n", r_satp()
  printf "\n当前进程:\n"
  set $p = myproc()
  if $p != 0
    printf "  pid = %d\n", $p->pid
    printf "  name = %s\n", $p->name
    printf "  k_pagetable = %p\n", $p->k_pagetable
  else
    printf "  无进程\n"
  end
  printf "\n完整调用栈:\n"
  bt
  printf "\n"
  stop
end

printf "调试断点已设置。输入 'continue' 或 'c' 开始执行。\n"
printf "\n可用的调试命令:\n"
printf "  debug_kvmpa         - 在 kvmpa 中显示调试信息\n"
printf "  debug_walk_result  - 显示 walk 的结果\n"
printf "  debug_pagetable_switch - 显示页表切换信息\n"
printf "  debug_kerneltrap   - 显示内核 trap 信息\n"

