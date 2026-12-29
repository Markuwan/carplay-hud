/* Emulator only: the original reads memory at uneven addresses. A real MIPS kernel does those
 * accesses itself; qemu sends SIGBUS instead, so this handler does what the kernel does. */
int sigaction(int, const void *, void *);
static int fixed_up;
static void on_bus(int sig, void *info, u8 *uc) {
    u32 *pc = (u32 *)(uc + 32), *r = (u32 *)(uc + 40), at = *pc, in = *(u32 *)at, next = at + 4;
#define R(n) r[2 * (n)]
    u32 op = in >> 26, rs = R(in >> 21 & 31), rt = R(in >> 16 & 31);
    int off = (short)in, delay = 1, take = 0;
    u8 *a;
    (void)info;
    if (op == 4 || op == 20) take = rs == rt;
    else if (op == 5 || op == 21) take = rs != rt;
    else if (op == 6) take = (int)rs <= 0;
    else if (op == 7) take = (int)rs > 0;
    else if (op == 1) { take = (in >> 16 & 1) ? (int)rs >= 0 : (int)rs < 0; if (in >> 20 & 1) R(31) = at + 8; }
    else if (op == 0 && ((in & 63) == 8 || (in & 63) == 9)) { next = rs; if ((in & 63) == 9) R(in >> 11 & 31) = at + 8; }
    else if (op == 2 || op == 3) { next = ((at + 4) & 0xf0000000) | (in & 0x3ffffff) << 2; if (op == 3) R(31) = at + 8; }
    else delay = 0;
    if (delay) {
        if (op != 0 && op != 2 && op != 3) next = take ? at + 4 + off * 4 : at + 8;
        in = *(u32 *)(at + 4);
        op = in >> 26;
        off = (short)in;
    }
    a = (u8 *)(R(in >> 21 & 31) + off);
    rt = in >> 16 & 31;
    if (op == 35) R(rt) = a[0] | a[1] << 8 | a[2] << 16 | (u32)a[3] << 24;
    else if (op == 33) R(rt) = (short)(a[0] | a[1] << 8);
    else if (op == 37) R(rt) = a[0] | a[1] << 8;
    else if (op == 43) { u32 v = R(rt); a[0] = v; a[1] = v >> 8; a[2] = v >> 16; a[3] = v >> 24; }
    else if (op == 41) { a[0] = R(rt); a[1] = R(rt) >> 8; }
    else { printf("SIGBUS %d at %x: %08x not handled\n", sig, at, in); fflush(0); _exit(99); }
    r[1] = 0; r[0] = 0;
    *pc = next;
    pc[1] = 0;
    fixed_up++;
}
static void allow_unaligned(void) {
    static u32 sa[36];
    sa[0] = 8 | 0x08000000; /* SA_SIGINFO, SA_ONSTACK on MIPS */
    sa[1] = (u32)on_bus;
    sigaction(10, sa, 0);
}
