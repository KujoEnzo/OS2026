// Extra checks for the temporary QEMU test kernel only.
#include <assert.h>
#include <default_sched.h>
#include <proc.h>
#include <stdio.h>

void test_lab6_stride_scheduler(void);

void check_stride(void)
{
    test_lab6_stride_scheduler();
    struct sched_class *s = &stride_sched_class;
    struct run_queue q;
    static struct proc_struct a, b, c;
    s->init(&q);
    assert(s->pick_next(&q) == NULL && q.proc_num == 0);

    a.lab6_stride = 0xfffffffeU;
    a.time_slice = -1;
    s->enqueue(&q, &a);
    assert(a.time_slice == MAX_TIME_SLICE && a.rq == &q);
    b.lab6_stride = 2;
    b.time_slice = 2;
    s->enqueue(&q, &b);
    c.lab6_stride = 4;
    s->enqueue(&q, &c);
    s->dequeue(&q, &b);  // Remove a non-root node.
    assert(b.rq == NULL && b.time_slice == 2 && q.proc_num == 2);
    assert(s->pick_next(&q) == &a && a.lab6_stride == 0x7ffffffdU);
    assert(a.rq == &q && q.proc_num == 2);
    s->dequeue(&q, &a);
    assert(!a.lab6_run_pool.parent && !a.lab6_run_pool.left && !a.lab6_run_pool.right);
    c.lab6_priority = 0xffffffffU;
    assert(s->pick_next(&q) == &c && c.lab6_stride == 5);
    s->dequeue(&q, &c);
    assert(!q.proc_num && !q.lab6_run_pool && !s->pick_next(&q));
    s->proc_tick(&q, &b);
    assert(b.time_slice == 1 && !b.need_resched);
    s->proc_tick(&q, &b);
    s->proc_tick(&q, &b);
    assert(b.time_slice == 0 && b.need_resched);
    cprintf("[Stride] heap, wraparound, zero and high priority, slices: PASS\n");

    // Count dispatches with fixed weights, independent of QEMU host speed.
    static struct proc_struct tasks[5];
    for (int i = 0; i < 5; i++)
    {
        tasks[i].lab6_priority = i + 1;
        s->enqueue(&q, &tasks[i]);
    }
    for (int i = 0; i < 15000; i++)
    {
        struct proc_struct *p = s->pick_next(&q);
        assert(p && p->rq == &q && q.proc_num == 5);
        s->dequeue(&q, p);
        p->runs++;
        s->enqueue(&q, p);
    }
    cprintf("[Stride] dispatches:");
    for (int i = 0; i < 5; i++)
    {
        cprintf(" %d", tasks[i].runs);
        assert(tasks[i].runs == 1000 * (i + 1));
        s->dequeue(&q, &tasks[i]);
    }
    assert(!q.proc_num && !q.lab6_run_pool);
    cprintf("\n");
}
