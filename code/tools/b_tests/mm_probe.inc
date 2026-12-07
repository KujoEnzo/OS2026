/* Included only in the isolated test copy, before init_main. */
static void b_test_mm(void)
{
    size_t before = nr_free_pages();
    assert(current->mm == NULL);
    struct mm_struct *source = mm_create();
    assert(source != NULL && setup_pgdir(source) == 0);
    assert(mm_map(source, USERBASE, 3 * PGSIZE, VM_READ | VM_WRITE, NULL) == 0);
    struct Page *first = pgdir_alloc_page(source->pgdir, USERBASE, PTE_U | PTE_R | PTE_W);
    struct Page *last = pgdir_alloc_page(source->pgdir, USERBASE + 2 * PGSIZE, PTE_U | PTE_R);
    assert(first != NULL && last != NULL);
    memset(page2kva(first), 0x35, PGSIZE);
    memset(page2kva(last), 0x79, PGSIZE);
    mm_count_inc(source);
    current->mm = source;

    struct proc_struct *shared = alloc_proc(), *private = alloc_proc();
    assert(shared != NULL && private != NULL);
    assert(copy_mm(CLONE_VM, shared) == 0);
    assert(shared->mm == source && mm_count(source) == 2);
    assert(shared->pgdir == PADDR(source->pgdir));
    assert(mm_count_dec(shared->mm) == 1);
    kfree(shared);

    assert(copy_mm(0, private) == 0);
    assert(private->mm != source && mm_count(source) == 1);
    pte_t *src = get_pte(source->pgdir, USERBASE, 0);
    pte_t *dst = get_pte(private->mm->pgdir, USERBASE, 0);
    assert(src != NULL && dst != NULL && PTE_ADDR(*src) != PTE_ADDR(*dst));
    assert((*src & PTE_USER) == (*dst & PTE_USER));
    assert(memcmp(page2kva(pte2page(*src)), page2kva(pte2page(*dst)), PGSIZE) == 0);
    *(unsigned char *)page2kva(pte2page(*dst)) = 0xaa;
    assert(*(unsigned char *)page2kva(first) == 0x35);
    dst = get_pte(private->mm->pgdir, USERBASE + PGSIZE, 0);
    assert(dst == NULL || !(*dst & PTE_V));
    dst = get_pte(private->mm->pgdir, USERBASE + 2 * PGSIZE, 0);
    assert(dst != NULL && (*dst & PTE_USER) == (PTE_V | PTE_U | PTE_R));
    assert(*(unsigned char *)page2kva(pte2page(*dst)) == 0x79);

    assert(mm_count_dec(private->mm) == 0);
    exit_mmap(private->mm);
    put_pgdir(private->mm);
    mm_destroy(private->mm);
    kfree(private);
    current->mm = NULL;
    assert(mm_count_dec(source) == 0);
    exit_mmap(source);
    put_pgdir(source);
    mm_destroy(source);
    assert(nr_free_pages() == before);

    // Stress partial-page blocks and cross-page coalescing with live data.
    void *blocks[64];
    for (int round = 0; round < 4; round++) {
        for (int i = 0; i < 64; i++) {
            size_t size = 32 + (i * 131 + round * 17) % 1800;
            blocks[i] = kmalloc(size);
            assert(blocks[i] != NULL);
            memset(blocks[i], i, size);
        }
        for (int i = 0; i < 64; i++) {
            int index = (i * 17) % 64;
            size_t size = 32 + (index * 131 + round * 17) % 1800;
            unsigned char *bytes = blocks[index];
            for (size_t j = 0; j < size; j++) {
                assert(bytes[j] == index);
            }
            kfree(blocks[index]);
        }
        assert(nr_free_pages() == before);
    }
    cprintf("b_mm pass.\n");
}
