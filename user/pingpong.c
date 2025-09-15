#include "kernel/types.h"
#include "user/user.h"

int main(){
    int f2c[2];//father to child
    int c2f[2];//child to father
    char buf[1];
    int parent_pid, child_pid;
    parent_pid = getpid();

    //create pipes
    pipe(f2c);
    pipe(c2f);

    int pid = fork();

    if (pid==0){
        child_pid = getpid();
        close(f2c[1]);
        close(c2f[0]);//关闭父进程读写端

        //从父进程读数据
        read(f2c[0],buf,1);
        printf("%d: received ping from pid %d\n",child_pid,parent_pid);

        //向父进程发送响应
        write(c2f[1],"",1);

        close(f2c[0]);
        close(c2f[1]);
        exit(0);
    }else{ //父进程
        child_pid = pid;
        close(f2c[0]);
        close(c2f[1]);//关闭子进程读写端

        //向子进程发送数据
        write(f2c[1],"",1);

        //等待子进程响应
        read(c2f[0],buf,1);
        printf("%d: received pong from pid %d\n",parent_pid,child_pid);

        close(f2c[1]);
        close(c2f[0]);
        wait(0);//等待子进程结束
        exit(0);
    }
}    