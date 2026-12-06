#include <ulib.h>
#include <stdio.h>
#include <error.h>

static volatile int data = 17;
static volatile int bss;

int main(void)
{
    volatile int stack = 29;
    int parent = getpid(), status;
    assert(waitpid(-1, NULL) == -E_BAD_PROC);
    assert(kill(-1) == -E_INVAL);
    int pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        assert(getpid() != parent);
        assert(data == 17 && bss == 0 && stack == 29);
        assert(waitpid(parent, NULL) == -E_BAD_PROC);
        data = 71;
        bss = 83;
        stack = 97;
        yield();
        exit(-12345);
    }
    // Reject a text page, the unmapped stack guard, and a page-crossing buffer.
    assert(waitpid(pid, (int *)(uintptr_t)main) == -E_INVAL);
    assert(waitpid(pid, (int *)0x7ff00000) == -E_INVAL);
    assert(waitpid(pid, (int *)0x7ffffffe) == -E_INVAL);
    assert(waitpid(pid, &status) == 0 && status == -12345);
    assert(data == 17 && bss == 0 && stack == 29);
    assert(waitpid(pid, NULL) == -E_BAD_PROC);
    assert(wait() == -E_BAD_PROC);
    assert(kill(pid) == -E_INVAL);
    cprintf("b_lifecycle pass.\n");
    return 0;
}
