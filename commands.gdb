# 第一个断点：initcode进程
break exec
continue
p cpus[$tp]->proc->name

# 第二个断点：init进程  
break main
continue
p cpus[$tp]->proc->name

# 显示历史记录
dashboard history
q