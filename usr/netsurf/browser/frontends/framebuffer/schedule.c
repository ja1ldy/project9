/*
 * Copyright 2008 Vincent Sanders <vince@simtec.co.uk>
 *
 * This file is part of NetSurf, http://www.netsurf-browser.org/
 *
 * NetSurf is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; version 2 of the License.
 *
 * NetSurf is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdint.h>
#include <limits.h>
#include <time.h>
#include <stdlib.h>
#include "utils/errors.h"
#include "utils/log.h"
#include "framebuffer/schedule.h"

struct nscallback {
    struct nscallback *next;
    uint64_t deadline;
    void (*callback)(void *p);
    void *p;
};
static struct nscallback *schedule_list;

static uint64_t now_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

nserror framebuffer_schedule(int delay, void (*callback)(void *p), void *p)
{
    struct nscallback **link = &schedule_list;
    struct nscallback *entry = NULL;
    while (*link) {
        if ((*link)->callback == callback && (*link)->p == p) {
            entry = *link;
            *link = entry->next;
            break;
        }
        link = &(*link)->next;
    }
    if (delay < 0) {
        free(entry);
        return NSERROR_OK;
    }
    if (!entry) {
        entry = malloc(sizeof(*entry));
        if (!entry) return NSERROR_NOMEM;
    }
    entry->deadline = now_ms() + (unsigned)delay;
    entry->callback = callback;
    entry->p = p;
    link = &schedule_list;
    while (*link && (*link)->deadline <= entry->deadline)
        link = &(*link)->next;
    entry->next = *link;
    *link = entry;
    return NSERROR_OK;
}

int schedule_run(void)
{
    uint64_t now = now_ms();
    uint64_t start = now;
    for (unsigned count = 0; count < 32 && schedule_list &&
         schedule_list->deadline <= now; count++) {
        struct nscallback *entry = schedule_list;
        schedule_list = entry->next;
        entry->callback(entry->p);
        free(entry);
        now = now_ms();
        if (now - start >= 10) break;
    }
    if (!schedule_list) return -1;
    if (schedule_list->deadline <= now) return 0;
    uint64_t delay = schedule_list->deadline - now;
    return delay > INT_MAX ? INT_MAX : (int)delay;
}

void list_schedule(void)
{
    for (struct nscallback *entry = schedule_list; entry; entry = entry->next)
        NSLOG(netsurf, INFO, "scheduled callback %p", entry->p);
}
