gdb-multiarch kernel/kernel
# 第一个断点：initcode进程
break exec
continue
p cpus[$tp]->proc->name

# 第二个断点：init进程  
break *0x80002b2c
continue
p cpus[$tp]->proc->name

# 显示历史记录
dashboard history
q