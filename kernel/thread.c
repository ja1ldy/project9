/* SPDX-License-Identifier: ISC */
#include "p9.h"
/* Cooperative BSP-only kernel contexts. No interrupt may enter the scheduler. */
enum state { UNUSED, READY, RUNNING, EXITED };
struct thread {uint64_t sp;void (*fn)(void);enum state state;};
static struct thread threads[2];
static unsigned char stacks[2][12288] __attribute__((aligned(4096)));
static uint64_t scheduler_sp;
static unsigned current;
static unsigned trace[4], trace_count;
extern void context_switch(uint64_t *,uint64_t *);
static void yield(void) {
    struct thread *t=&threads[current];
    t->state=READY;context_switch(&t->sp,&scheduler_sp);
}
static _Noreturn void trampoline(void) {
    struct thread *t=&threads[current];t->fn();t->state=EXITED;
    context_switch(&t->sp,&scheduler_sp);halt();
}
static void worker(void) {
    if(trace_count<4) trace[trace_count++]=current;
    yield();
    if(trace_count<4) trace[trace_count++]=current;
}
int thread_test(void) {
    trace_count=0;
    for(unsigned i=0;i<2;++i) {
        vm_guard((uintptr_t)stacks[i]);
        uint64_t *sp=(uint64_t *)(void *)(stacks[i]+sizeof(stacks[i]))-8;
        for(unsigned j=0;j<8;++j) sp[j]=0;
        sp[6]=(uintptr_t)trampoline;
        threads[i]=(struct thread){(uintptr_t)sp,worker,READY};
    }
    for(unsigned pass=0;pass<4;++pass) {
        for(unsigned i=0;i<2;++i) if(threads[i].state==READY) {
            current=i;threads[i].state=RUNNING;
            context_switch(&scheduler_sp,&threads[i].sp);
        }
        if(threads[0].state==EXITED && threads[1].state==EXITED) break;
    }
    return threads[0].state==EXITED && threads[1].state==EXITED && trace_count==4 && trace[0]==0 && trace[1]==1 && trace[2]==0 && trace[3]==1;
}
