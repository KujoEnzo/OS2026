#include <proc.h>
#include <kmalloc.h>
#include <string.h>
#include <sync.h>
#include <pmm.h>
#include <error.h>
#include <sched.h>
#include <elf.h>
#include <vmm.h>
#include <trap.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>
#include <sbi.h>

/* ------------- process/thread mechanism design&implementation -------------
(an simplified Linux process/thread mechanism )
introduction:
  ucore implements a simple process/thread mechanism. process contains the independent memory sapce, at least one threads
for execution, the kernel data(for management), processor state (for context switch), files(in lab6), etc. ucore needs to
manage all these details efficiently. In ucore, a thread is just a special kind of process(share process's memory).
------------------------------
process state       :     meaning               -- reason
    PROC_UNINIT     :   uninitialized           -- alloc_proc
    PROC_SLEEPING   :   sleeping                -- try_free_pages, do_wait, do_sleep
    PROC_RUNNABLE   :   runnable(maybe running) -- proc_init, wakeup_proc,
    PROC_ZOMBIE     :   almost dead             -- do_exit

-----------------------------
process state changing:

  alloc_proc                                 RUNNING
      +                                   +--<----<--+
      +                                   + proc_run +
      V                                   +-->---->--+
PROC_UNINIT -- proc_init/wakeup_proc --> PROC_RUNNABLE -- try_free_pages/do_wait/do_sleep --> PROC_SLEEPING --
                                           A      +                                                           +
                                           |      +--- do_exit --> PROC_ZOMBIE                                +
                                           +                                                                  +
                                           -----------------------wakeup_proc----------------------------------
-----------------------------
process relations
parent:           proc->parent  (proc is children)
children:         proc->cptr    (proc is parent)
older sibling:    proc->optr    (proc is younger sibling)
younger sibling:  proc->yptr    (proc is older sibling)
-----------------------------
related syscall for process:
SYS_exit        : process exit,                           -->do_exit
SYS_fork        : create child process, dup mm            -->do_fork-->wakeup_proc
SYS_wait        : wait process                            -->do_wait
SYS_exec        : after fork, process execute a program   -->load a program and refresh the mm
SYS_clone       : create child thread                     -->do_fork-->wakeup_proc
SYS_yield       : process flag itself need resecheduling, -- proc->need_sched=1, then scheduler will rescheule this process
SYS_sleep       : process sleep                           -->do_sleep
SYS_kill        : kill process                            -->do_kill-->proc->flags |= PF_EXITING
                                                                 -->wakeup_proc-->do_wait-->do_exit
SYS_getpid      : get the process's pid

*/

// the process set's list
list_entry_t proc_list;

#define HASH_SHIFT 10
#define HASH_LIST_SIZE (1 << HASH_SHIFT)
#define pid_hashfn(x) (hash32(x, HASH_SHIFT))

// has list for process set based on pid
static list_entry_t hash_list[HASH_LIST_SIZE];

// idle proc
struct proc_struct *idleproc = NULL;
// init proc
struct proc_struct *initproc = NULL;
// current proc
struct proc_struct *current = NULL;

static int nr_process = 0;

void kernel_thread_entry(void);
void forkrets(struct trapframe *tf);
void switch_to(struct context *from, struct context *to);

//lab4 2412784: migrate idle and context switching.
void cpu_idle(void)
{
    while (1)
    {
        if (current->need_resched)
        {
            schedule();
        }
    }
}

void proc_run(struct proc_struct *proc)
{
    // switch.S uses these RV64 offsets; detect an incompatible PCB revision.
    static_assert(sizeof(struct context) == 14 * sizeof(uintptr_t));
    static_assert(offsetof(struct context, ra) == 0);
    static_assert(offsetof(struct context, sp) == sizeof(uintptr_t));
    static_assert(offsetof(struct context, s0) == 2 * sizeof(uintptr_t));
    static_assert(offsetof(struct context, s11) == 13 * sizeof(uintptr_t));
    if (proc != current)
    {
        bool intr_flag;
        local_intr_save(intr_flag);
        struct proc_struct *prev = current;
        current = proc;
        // pgdir is a physical address; encode an RV64 Sv39 satp value.
        uintptr_t satp = ((uintptr_t)SATP_MODE_SV39 << 60) |
                         (proc->pgdir >> RISCV_PGSHIFT);
        asm volatile("csrw satp, %0\n\tsfence.vma" : : "r"(satp) : "memory");
        switch_to(&prev->context, &proc->context);
        local_intr_restore(intr_flag);
    }
}


//lab5 function2 2412695 update alloc_proc
static struct proc_struct *
alloc_proc(void)
{
    struct proc_struct *proc = kmalloc(sizeof(*proc));
    if (proc == NULL) {
        return NULL;
    }
    memset(proc, 0, sizeof(*proc));
    proc->state = PROC_UNINIT;
    proc->pid = -1;
    proc->pgdir = boot_pgdir_pa;
    list_init(&proc->list_link);
    list_init(&proc->hash_link);

    //lab6 function1-1 2412695 update alloc_proc
    proc->rq = NULL;
    list_init(&proc->run_link);
    proc->time_slice = 0;
    skew_heap_init(&proc->lab6_run_pool);
    proc->lab6_stride = 0;
    proc->lab6_priority = 1;
    return proc;
}


// set_proc_name - set the name of proc
char *
set_proc_name(struct proc_struct *proc, const char *name)
{
    size_t len = strnlen(name, PROC_NAME_LEN);
    memmove(proc->name, name, len);
    memset(proc->name + len, 0, sizeof(proc->name) - len);
    return proc->name;
}

// get_proc_name - get the name of proc
char *
get_proc_name(struct proc_struct *proc)
{
    static char name[PROC_NAME_LEN + 1];
    memset(name, 0, sizeof(name));
    return memcpy(name, proc->name, PROC_NAME_LEN);
}

// set_links - set the relation links of process
static void
set_links(struct proc_struct *proc)
{
    list_add(&proc_list, &(proc->list_link));
    proc->yptr = NULL;
    if ((proc->optr = proc->parent->cptr) != NULL)
    {
        proc->optr->yptr = proc;
    }
    proc->parent->cptr = proc;
    nr_process++;
}

// remove_links - clean the relation links of process
static void
remove_links(struct proc_struct *proc)
{
    list_del(&(proc->list_link));
    if (proc->optr != NULL)
    {
        proc->optr->yptr = proc->yptr;
    }
    if (proc->yptr != NULL)
    {
        proc->yptr->optr = proc->optr;
    }
    else
    {
        proc->parent->cptr = proc->optr;
    }
    nr_process--;
}

// get_pid - alloc a unique pid for process
static int
get_pid(void)
{
    static_assert(MAX_PID > MAX_PROCESS);
    struct proc_struct *proc;
    list_entry_t *list = &proc_list, *le;
    static int next_safe = MAX_PID, last_pid = MAX_PID;
    if (++last_pid >= MAX_PID)
    {
        last_pid = 1;
        goto inside;
    }
    if (last_pid >= next_safe)
    {
    inside:
        next_safe = MAX_PID;
    repeat:
        le = list;
        while ((le = list_next(le)) != list)
        {
            proc = le2proc(le, list_link);
            if (proc->pid == last_pid)
            {
                if (++last_pid >= next_safe)
                {
                    if (last_pid >= MAX_PID)
                    {
                        last_pid = 1;
                    }
                    next_safe = MAX_PID;
                    goto repeat;
                }
            }
            else if (proc->pid > last_pid && next_safe > proc->pid)
            {
                next_safe = proc->pid;
            }
        }
    }
    return last_pid;
}






// forkret -- the first kernel entry point of a new thread/process
// NOTE: the addr of forkret is setted in copy_thread function
//       after switch_to, the current proc will execute here.
static void
forkret(void)
{
    forkrets(current->tf);
}

// hash_proc - add proc into proc hash_list
static void
hash_proc(struct proc_struct *proc)
{
    list_add(hash_list + pid_hashfn(proc->pid), &(proc->hash_link));
}

// unhash_proc - delete proc from proc hash_list
static void
unhash_proc(struct proc_struct *proc)
{
    list_del(&(proc->hash_link));
}

// find_proc - find proc frome proc hash_list according to pid
struct proc_struct *
find_proc(int pid)
{
    if (0 < pid && pid < MAX_PID)
    {
        list_entry_t *list = hash_list + pid_hashfn(pid), *le = list;
        while ((le = list_next(le)) != list)
        {
            struct proc_struct *proc = le2proc(le, hash_link);
            if (proc->pid == pid)
            {
                return proc;
            }
        }
    }
    return NULL;
}

//lab5 function2 2412695 update kernel_thread
int
kernel_thread(int (*fn)(void *), void *arg, uint32_t clone_flags)
{
    if (fn == NULL) {
        return -E_INVAL;
    }
    struct trapframe tf;
    memset(&tf, 0, sizeof(tf));
    tf.gpr.s0 = (uintptr_t)fn;
    tf.gpr.s1 = (uintptr_t)arg;
    tf.status = (read_csr(sstatus) | SSTATUS_SPP | SSTATUS_SPIE) & ~SSTATUS_SIE;
    tf.epc = (uintptr_t)kernel_thread_entry;
    return do_fork(clone_flags | CLONE_VM, 0, &tf);
}


// setup_kstack - alloc pages with size KSTACKPAGE as process kernel stack
static int
setup_kstack(struct proc_struct *proc)
{
    struct Page *page = alloc_pages(KSTACKPAGE);
    if (page != NULL)
    {
        proc->kstack = (uintptr_t)page2kva(page);
        return 0;
    }
    return -E_NO_MEM;
}

// put_kstack - free the memory space of process kernel stack
static void
put_kstack(struct proc_struct *proc)
{
    free_pages(kva2page((void *)(proc->kstack)), KSTACKPAGE);
}

// setup_pgdir - alloc one page as PDT
static int
setup_pgdir(struct mm_struct *mm)
{
    struct Page *page;
    if ((page = alloc_page()) == NULL)
    {
        return -E_NO_MEM;
    }
    pde_t *pgdir = page2kva(page);
    memcpy(pgdir, boot_pgdir_va, PGSIZE);

    mm->pgdir = pgdir;
    return 0;
}

// put_pgdir - free the memory space of PDT
static void
put_pgdir(struct mm_struct *mm)
{
    free_page(kva2page(mm->pgdir));
}

//lab5 function3 2412784
static int
copy_mm(uint32_t clone_flags, struct proc_struct *proc)
{
    struct mm_struct *old = current->mm, *mm;
    if (old == NULL) {
        return 0;
    }
    if (clone_flags & CLONE_VM) {
        mm = old;
    } else {
        if ((mm = mm_create()) == NULL) {
            return -E_NO_MEM;
        }
        int ret = setup_pgdir(mm);
        if (ret != 0) {
            mm_destroy(mm);
            return ret;
        }
        lock_mm(old);
        ret = dup_mmap(mm, old);
        unlock_mm(old);
        if (ret != 0) {
            exit_mmap(mm);
            put_pgdir(mm);
            mm_destroy(mm);
            return ret;
        }
    }
    mm_count_inc(mm);
    proc->mm = mm;
    proc->pgdir = PADDR(mm->pgdir);
    return 0;
}

//lab4/lab5 function3 2412784
static void
copy_thread(struct proc_struct *proc, uintptr_t stack, struct trapframe *tf)
{
    proc->tf = (struct trapframe *)(proc->kstack + KSTACKSIZE) - 1;
    *proc->tf = *tf;
    proc->tf->gpr.a0 = 0;
    proc->tf->gpr.sp = stack != 0 ? stack : (uintptr_t)proc->tf;
    proc->tf->status &= ~SSTATUS_SIE;
    proc->context.ra = (uintptr_t)forkret;
    proc->context.sp = (uintptr_t)proc->tf;
}

int
do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf)
{
    if (nr_process >= MAX_PROCESS) {
        return -E_NO_FREE_PROC;
    }
    struct proc_struct *proc = alloc_proc();
    if (proc == NULL) {
        return -E_NO_MEM;
    }
    proc->parent = current;
    assert(current->wait_state == 0);
    int ret = setup_kstack(proc);
    if (ret != 0) {
        goto free_proc;
    }
    ret = copy_mm(clone_flags, proc);
    if (ret != 0) {
        put_kstack(proc);
        goto free_proc;
    }
    copy_thread(proc, stack, tf);
    bool intr_flag;
    local_intr_save(intr_flag);
    proc->pid = get_pid();
    hash_proc(proc);
    set_links(proc);
    wakeup_proc(proc);
    local_intr_restore(intr_flag);
    return proc->pid;

free_proc:
    kfree(proc);
    return ret;
}



//lab5 function2 2412695
static int
load_segment(struct mm_struct *mm, const struct proghdr *ph, const unsigned char *binary)
{
    uint32_t vm_flags = 0, perm = PTE_U;
    if (ph->p_flags & (ELF_PF_R | ELF_PF_W)) {
        vm_flags |= VM_READ;
        perm |= PTE_R;
    }
    if (ph->p_flags & ELF_PF_W) {
        vm_flags |= VM_WRITE;
        perm |= PTE_W;
    }
    if (ph->p_flags & ELF_PF_X) {
        vm_flags |= VM_EXEC;
        perm |= PTE_X;
    }
    if (vm_flags == 0) {
        return -E_INVAL_ELF;
    }
    uintptr_t map_start = ROUNDDOWN(ph->p_va, PGSIZE);
    uintptr_t map_end = ROUNDUP(ph->p_va + ph->p_memsz, PGSIZE);
    list_entry_t *list = &mm->mmap_list;
    for (list_entry_t *entry = list_next(list); entry != list; entry = list_next(entry)) {
        struct vma_struct *vma = le2vma(entry, list_link);
        if (map_start < vma->vm_end && vma->vm_start < map_end) {
            return -E_INVAL_ELF;
        }
    }
    int ret = mm_map(mm, ph->p_va, ph->p_memsz, vm_flags, NULL);
    if (ret != 0) {
        return ret == -E_INVAL ? -E_INVAL_ELF : ret;
    }

    uintptr_t file_end = ph->p_va + ph->p_filesz;
    uintptr_t mem_end = ph->p_va + ph->p_memsz;
    for (uintptr_t va = ROUNDDOWN(ph->p_va, PGSIZE); va < mem_end; va += PGSIZE) {
        struct Page *page = pgdir_alloc_page(mm->pgdir, va, perm);
        if (page == NULL) {
            return -E_NO_MEM;
        }
        unsigned char *dst = page2kva(page);
        memset(dst, 0, PGSIZE);
        uintptr_t start = va > ph->p_va ? va : ph->p_va;
        uintptr_t end = va + PGSIZE < file_end ? va + PGSIZE : file_end;
        if (start < end) {
            memcpy(dst + (start - va),
                   binary + ph->p_offset + (start - ph->p_va), end - start);
        }
    }
    return 0;
}

static bool
exec_range_readable(struct mm_struct *mm, uintptr_t start, size_t len)
{
    if (!user_mem_check(mm, start, len, 0)) {
        return 0;
    }
    if (mm != NULL) {
        for (uintptr_t va = ROUNDDOWN(start, PGSIZE); va < start + len; va += PGSIZE) {
            pte_t *pte = get_pte(mm->pgdir, va, 0);
            const pte_t read_user = PTE_V | PTE_U | PTE_R;
            if (pte == NULL || (*pte & read_user) != read_user) {
                return 0;
            }
        }
    }
    return 1;
}

static int
load_icode(unsigned char *binary, size_t size)
{
    struct elfhdr elf;
    if (size < sizeof(elf)) {
        return -E_INVAL_ELF;
    }
    memcpy(&elf, binary, sizeof(elf));
    if (elf.e_magic != ELF_MAGIC || elf.e_elf[0] != ELF_CLASS_64 ||
        elf.e_elf[1] != ELF_DATA_LSB || elf.e_elf[2] != ELF_VERSION ||
        elf.e_type != ELF_ET_EXEC || elf.e_machine != ELF_EM_RISCV ||
        elf.e_version != ELF_VERSION || elf.e_ehsize != sizeof(elf) ||
        elf.e_phentsize != sizeof(struct proghdr) || elf.e_phoff > size ||
        elf.e_phnum > (size - elf.e_phoff) / sizeof(struct proghdr)) {
        return -E_INVAL_ELF;
    }

    struct mm_struct *mm = mm_create();
    if (mm == NULL) {
        return -E_NO_MEM;
    }
    int ret = setup_pgdir(mm);
    if (ret != 0) {
        goto free_mm;
    }

    bool entry_is_executable = 0;
    const uintptr_t stack_bottom = USTACKTOP - USTACKSIZE;
    for (size_t i = 0; i < elf.e_phnum; i++) {
        struct proghdr ph;
        memcpy(&ph, binary + elf.e_phoff + i * sizeof(ph), sizeof(ph));
        if (ph.p_type != ELF_PT_LOAD) {
            continue;
        }
        if (ph.p_filesz > ph.p_memsz || ph.p_offset > size ||
            ph.p_filesz > size - ph.p_offset) {
            ret = -E_INVAL_ELF;
            goto free_mappings;
        }
        if (ph.p_memsz == 0) {
            continue;
        }
        if (ph.p_va < USERBASE || ph.p_va >= stack_bottom ||
            ph.p_memsz > stack_bottom - ph.p_va) {
            ret = -E_INVAL_ELF;
            goto free_mappings;
        }
        ret = load_segment(mm, &ph, binary);
        if (ret != 0) {
            goto free_mappings;
        }
        if ((ph.p_flags & ELF_PF_X) != 0 && elf.e_entry >= ph.p_va &&
            elf.e_entry < ph.p_va + ph.p_memsz) {
            entry_is_executable = 1;
        }
    }
    if (!entry_is_executable || (elf.e_entry & 1) != 0) {
        ret = -E_INVAL_ELF;
        goto free_mappings;
    }

    ret = mm_map(mm, stack_bottom, USTACKSIZE, VM_READ | VM_WRITE | VM_STACK, NULL);
    if (ret != 0) {
        goto free_mappings;
    }
    // Lab5 has no demand paging. Keep the bottom page unmapped as a guard.
    for (uintptr_t va = stack_bottom + PGSIZE; va < USTACKTOP; va += PGSIZE) {
        struct Page *page = pgdir_alloc_page(mm->pgdir, va, PTE_U | PTE_R | PTE_W);
        if (page == NULL) {
            ret = -E_NO_MEM;
            goto free_mappings;
        }
        memset(page2kva(page), 0, PGSIZE);
    }

    // The source image may be in the old mm. Replace it only after loading.
    struct mm_struct *old_mm = current->mm;
    mm_count_inc(mm);
    current->mm = mm;
    current->pgdir = PADDR(mm->pgdir);
    lsatp(current->pgdir);
    flush_tlb();
    asm volatile("fence.i" : : : "memory");
    if (old_mm != NULL && mm_count_dec(old_mm) == 0) {
        exit_mmap(old_mm);
        put_pgdir(old_mm);
        mm_destroy(old_mm);
    }

    struct trapframe *tf = current->tf;
    uintptr_t status = read_csr(sstatus);
    memset(tf, 0, sizeof(*tf));
    tf->gpr.sp = USTACKTOP;
    tf->epc = elf.e_entry;
    tf->status = (status | SSTATUS_SPIE | SSTATUS_SUM) & ~(SSTATUS_SPP | SSTATUS_SIE);
    return 0;

free_mappings:
    exit_mmap(mm);
    put_pgdir(mm);
free_mm:
    mm_destroy(mm);
    return ret;
}

int
do_execve(const char *name, size_t len, unsigned char *binary, size_t size)
{
    char proc_name[PROC_NAME_LEN + 1] = {0};
    if (len > PROC_NAME_LEN) {
        len = PROC_NAME_LEN;
    }
    struct mm_struct *mm = current->mm;
    if ((len != 0 && !exec_range_readable(mm, (uintptr_t)name, len)) ||
        !exec_range_readable(mm, (uintptr_t)binary, size)) {
        return -E_INVAL;
    }
    if (len != 0) {
        memcpy(proc_name, name, len);
    }
    int ret = load_icode(binary, size);
    if (ret == 0) {
        set_proc_name(current, proc_name);
    }
    return ret;
}

//lab5 function2 (wait assigned to B) 2412784
int
do_wait(int pid, int *code_store)
{
    struct mm_struct *mm = current->mm;
    if (code_store != NULL) {
        if (!user_mem_check(mm, (uintptr_t)code_store, sizeof(*code_store), 1)) {
            return -E_INVAL;
        }
        // VMA permission alone does not prove that a guard page is mapped.
        if (mm != NULL) {
            uintptr_t end = (uintptr_t)code_store + sizeof(*code_store);
            for (uintptr_t va = ROUNDDOWN((uintptr_t)code_store, PGSIZE);
                 va < end; va += PGSIZE) {
                pte_t *pte = get_pte(mm->pgdir, va, 0);
                const pte_t writable = PTE_V | PTE_U | PTE_W;
                if (pte == NULL || (*pte & writable) != writable) {
                    return -E_INVAL;
                }
            }
        }
    }
    bool intr_flag;
    local_intr_save(intr_flag);
    for (;;) {
        struct proc_struct *child = NULL;
        bool has_child = 0;
        if (pid > 0) {
            child = find_proc(pid);
            if (child != NULL && child->parent == current) {
                has_child = 1;
                if (child->state != PROC_ZOMBIE) {
                    child = NULL;
                }
            } else {
                child = NULL;
            }
        } else if (pid == 0) {
            for (child = current->cptr; child != NULL; child = child->optr) {
                has_child = 1;
                if (child->state == PROC_ZOMBIE) {
                    break;
                }
            }
        }
        if (child != NULL) {
            assert(child != idleproc && child != initproc);
            if (code_store != NULL) {
                *code_store = child->exit_code;
            }
            unhash_proc(child);
            remove_links(child);
            put_kstack(child);
            kfree(child);
            local_intr_restore(intr_flag);
            return 0;
        }
        if (!has_child) {
            local_intr_restore(intr_flag);
            return -E_BAD_PROC;
        }
        // Scan and sleep are atomic with respect to child exit on this CPU.
        current->state = PROC_SLEEPING;
        current->wait_state = WT_CHILD;
        schedule();
        if (current->flags & PF_EXITING) {
            local_intr_restore(intr_flag);
            do_exit(-E_KILLED);
        }
    }
}


//lab5 function4 2412784
int
do_exit(int error_code)
{
    if (current == idleproc || current == initproc) {
        panic("idle/init must not exit");
    }
    struct mm_struct *mm = current->mm;
    if (mm != NULL) {
        // Stop using the user page tables before freeing their pages.
        lsatp(boot_pgdir_pa);
        flush_tlb();
        current->mm = NULL;
        current->pgdir = boot_pgdir_pa;
        if (mm_count_dec(mm) == 0) {
            exit_mmap(mm);
            put_pgdir(mm);
            mm_destroy(mm);
        }
    }
    bool intr_flag;
    local_intr_save(intr_flag);
    current->state = PROC_ZOMBIE;
    current->exit_code = error_code;
    if (current->parent->wait_state == WT_CHILD) {
        wakeup_proc(current->parent);
    }
    // init adopts all children, including zombies that still need reaping.
    while (current->cptr != NULL) {
        struct proc_struct *child = current->cptr;
        current->cptr = child->optr;
        if (current->cptr != NULL) {
            current->cptr->yptr = NULL;
        }
        child->parent = initproc;
        child->yptr = NULL;
        child->optr = initproc->cptr;
        if (child->optr != NULL) {
            child->optr->yptr = child;
        }
        initproc->cptr = child;
        if (child->state == PROC_ZOMBIE && initproc->wait_state == WT_CHILD) {
            wakeup_proc(initproc);
        }
    }
    local_intr_restore(intr_flag);
    schedule();
    panic("zombie process resumed");
}

int
do_yield(void)
{
    current->need_resched = 1;
    return 0;
}

int
do_kill(int pid)
{
    struct proc_struct *proc = find_proc(pid);
    if (proc == NULL) {
        return -E_INVAL;
    }
    bool intr_flag;
    local_intr_save(intr_flag);
    if (proc->flags & PF_EXITING) {
        local_intr_restore(intr_flag);
        return -E_KILLED;
    }
    proc->flags |= PF_EXITING;
    if (proc->wait_state & WT_INTERRUPTED) {
        wakeup_proc(proc);
    }
    local_intr_restore(intr_flag);
    return 0;
}


#define __KERNEL_EXECVE(name, binary, size) ({           \
    cprintf("kernel_execve: pid = %d, name = \"%s\".\n", \
            current->pid, name);                         \
    kernel_execve(name, binary, (size_t)(size));         \
})

#define KERNEL_EXECVE(x) ({                                    \
    extern unsigned char _binary_obj___user_##x##_out_start[], \
        _binary_obj___user_##x##_out_size[];                   \
    __KERNEL_EXECVE(#x, _binary_obj___user_##x##_out_start,    \
                    _binary_obj___user_##x##_out_size);        \
})

#define __KERNEL_EXECVE2(x, xstart, xsize) ({   \
    extern unsigned char xstart[], xsize[];     \
    __KERNEL_EXECVE(#x, xstart, (size_t)xsize); \
})

#define KERNEL_EXECVE2(x, xstart, xsize) __KERNEL_EXECVE2(x, xstart, xsize)


//lab5 function2 2412695
static int
kernel_execve(const char *name, unsigned char *binary, size_t size)
{
    bool intr_flag;
    local_intr_save(intr_flag);
    struct trapframe *old_tf = current->tf;
    current->tf = (struct trapframe *)(current->kstack + KSTACKSIZE) - 1;
    int ret = do_execve(name, strlen(name), binary, size);
    if (ret == 0) {
        forkrets(current->tf);
        panic("forkrets returned after kernel_execve");
    }
    current->tf = old_tf;
    local_intr_restore(intr_flag);
    return ret;
}

static int
user_main(void *arg)
{
#ifdef TEST
    int ret = KERNEL_EXECVE2(TEST, TESTSTART, TESTSIZE);
#else
    int ret = KERNEL_EXECVE(priority);
#endif
    panic("cannot start the first user program: %e", ret);
}

static int
init_main(void *arg)
{
    size_t free_pages_before = nr_free_pages();
    int pid = kernel_thread(user_main, NULL, 0);
    if (pid <= 0) {
        panic("cannot create user_main: %e", pid);
    }
    while (do_wait(0, NULL) == 0) {
        schedule();
    }
    cprintf("all user-mode processes have quit.\n");
    assert(current == initproc && current->cptr == NULL);
    assert(nr_process == 2 && list_next(&proc_list) == &current->list_link);
    assert(nr_free_pages() == free_pages_before);
    cprintf("init check memory pass.\n");
    // No user work remains. End this QEMU run after all checks have passed.
    sbi_shutdown();
    panic("SBI shutdown returned");
}

void
proc_init(void)
{
    list_init(&proc_list);
    for (size_t i = 0; i < HASH_LIST_SIZE; i++) {
        list_init(&hash_list[i]);
    }
    idleproc = alloc_proc();
    if (idleproc == NULL) {
        panic("cannot allocate idleproc");
    }
    idleproc->pid = 0;
    idleproc->state = PROC_RUNNABLE;
    idleproc->kstack = (uintptr_t)bootstack;
    idleproc->need_resched = 1;
    set_proc_name(idleproc, "idle");
    current = idleproc;
    nr_process = 1;

    int pid = kernel_thread(init_main, NULL, 0);
    if (pid <= 0 || (initproc = find_proc(pid)) == NULL) {
        panic("cannot create initproc: %d", pid);
    }
    set_proc_name(initproc, "init");
    assert(initproc->pid == 1);
}

// For lab6, set the process's priority (bigger value will get more CPU time)
void lab6_set_priority(uint32_t priority)
{
    cprintf("set priority to %d\n", priority);
    if (priority == 0)
        current->lab6_priority = 1;
    else
        current->lab6_priority = priority;
}
