#include <ulib.h>
#include <stdio.h>
#include <error.h>

// Force a mid-copy allocation failure with QEMU's fixed 128 MiB RAM.
static volatile unsigned char arena[24 * 1024 * 1024];

int main(void)
{
    int children[12], count = 0, ret = 0, status;
    arena[0] = 37;
    arena[sizeof(arena) - 1] = 91;
    for (; count < 12; count++) {
        ret = fork();
        if (ret == 0) {
            assert(arena[0] == 37 && arena[sizeof(arena) - 1] == 91);
            for (;;) {
                yield();
            }
        }
        if (ret < 0) {
            break;
        }
        children[count] = ret;
    }
    assert(count > 0 && count < 12 && ret == -E_NO_MEM);
    // Repeated failure must leave the parent address space usable.
    for (int i = 0; i < 3; i++) {
        assert(fork() == -E_NO_MEM);
    }
    for (int i = 0; i < count; i++) {
        assert(kill(children[i]) == 0);
        assert(waitpid(children[i], &status) == 0 && status == -E_KILLED);
    }
    assert(wait() == -E_BAD_PROC);
    ret = fork();
    assert(ret >= 0);
    if (ret == 0) {
        exit(42);
    }
    assert(waitpid(ret, &status) == 0 && status == 42);
    cprintf("b_oom pass.\n");
    return 0;
}
