#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include "utils/errors.h"
#include "framebuffer/schedule.h"

static uint64_t clock_ms;
static int order[64], used;
static int spins;

int clock_gettime(clockid_t id, struct timespec *ts)
{
    assert(id == CLOCK_MONOTONIC);
    ts->tv_sec = clock_ms / 1000;
    ts->tv_nsec = (clock_ms % 1000) * 1000000;
    return 0;
}

void nslog_log(const char *file, const char *func, int line, const char *fmt, ...)
{
    (void)file; (void)func; (void)line; (void)fmt;
}

static void record(void *p)
{
    order[used++] = (int)(intptr_t)p;
}

static void repeat(void *p)
{
    spins++;
    assert(framebuffer_schedule(0, repeat, p) == NSERROR_OK);
}

int main(void)
{
    assert(schedule_run() == -1);
    assert(framebuffer_schedule(10, record, (void *)1) == NSERROR_OK);
    assert(framebuffer_schedule(0, record, (void *)2) == NSERROR_OK);
    assert(framebuffer_schedule(10, record, (void *)3) == NSERROR_OK);
    assert(schedule_run() == 10 && used == 1 && order[0] == 2);
    clock_ms = 10;
    assert(schedule_run() == -1 && used == 3 && order[1] == 1 && order[2] == 3);
    assert(framebuffer_schedule(100, record, (void *)4) == NSERROR_OK);
    assert(framebuffer_schedule(0, record, (void *)4) == NSERROR_OK);
    assert(schedule_run() == -1 && used == 4 && order[3] == 4);
    assert(framebuffer_schedule(0, repeat, NULL) == NSERROR_OK);
    assert(framebuffer_schedule(0, record, (void *)5) == NSERROR_OK);
    assert(schedule_run() == 0 && used == 5 && spins == 31);
    assert(framebuffer_schedule(-1, repeat, NULL) == NSERROR_OK);
    assert(schedule_run() == -1);
    puts("NetSurf scheduler tests passed");
    return 0;
}
