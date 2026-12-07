#include <stdio.h>
#include <ulib.h>

int zero;

int
main(void) {
    // Test the RISC-V DIV instruction. C division by zero is undefined and
    // modern GCC may fold 1 / zero into a value other than the ISA result.
    int value;
    asm volatile("divw %0, %1, %2" : "=r"(value) : "r"(1), "r"(zero));
    cprintf("value is %d.\n", value);
    panic("FAIL: T.T\n");
}

