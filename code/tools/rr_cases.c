// Runs only in the temporary test kernel, after proc_init with IRQs disabled.
#include <assert.h>
#include <default_sched.h>
#include <proc.h>
#include <stdio.h>

void test_lab6_rr_scheduler(void);

void check_rr(void)
{
    test_lab6_rr_scheduler();

    assert(idleproc->rq == NULL && list_empty(&idleproc->run_link));
    assert(idleproc->time_slice == 0 && idleproc->lab6_priority == 1);
    assert(idleproc->lab6_stride == 0 && idleproc->lab6_run_pool.parent == NULL);
    assert(idleproc->lab6_run_pool.left == NULL && idleproc->lab6_run_pool.right == NULL);
    assert(initproc->rq != NULL && initproc->rq->proc_num == 1);
    assert(initproc->time_slice == MAX_TIME_SLICE);

    struct sched_class *rr = &default_sched_class;
    struct run_queue q = {0};
    struct proc_struct a = {0}, b = {0};
    list_init(&a.run_link);
    list_init(&b.run_link);
    rr->init(&q);
    assert(rr->pick_next(&q) == NULL);

    a.time_slice = -1;
    b.time_slice = 2;
    rr->enqueue(&q, &a);
    rr->enqueue(&q, &b);
    assert(a.time_slice == MAX_TIME_SLICE && b.time_slice == 2);
    assert(a.rq == &q && b.rq == &q && q.proc_num == 2);
    assert(rr->pick_next(&q) == &a && rr->pick_next(&q) == &a);
    rr->dequeue(&q, &a);
    assert(a.rq == NULL && list_empty(&a.run_link) && q.proc_num == 1);
    a.time_slice = MAX_TIME_SLICE + 1;
    rr->enqueue(&q, &a);
    assert(a.time_slice == MAX_TIME_SLICE && rr->pick_next(&q) == &b);
    rr->dequeue(&q, &b);
    rr->proc_tick(&q, &b);
    assert(b.time_slice == 1 && !b.need_resched);
    rr->proc_tick(&q, &b);
    rr->proc_tick(&q, &b);
    assert(b.time_slice == 0 && b.need_resched);
    rr->enqueue(&q, &b);
    assert(b.time_slice == MAX_TIME_SLICE && rr->pick_next(&q) == &a);
    rr->dequeue(&q, &a);
    rr->dequeue(&q, &b);
    assert(q.proc_num == 0 && list_empty(&q.run_list) && rr->pick_next(&q) == NULL);
    cprintf("[RR] PCB, FIFO, remaining slice, expiry and empty queue passed.\n");
}
