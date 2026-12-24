// init for the qemu-system-x86_64 full-system oracle.
// Runs /test as a child, waits for it, prints QEMU_EXIT=<code> on the serial
// console, then powers the VM off. Built static x86-64 Linux ELF.
typedef unsigned long u64;

static long sys(long n, long a, long b, long c, long d) {
  long r;
  register long r10 __asm__("r10") = d;
  __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10) : "rcx", "r11", "memory");
  return r;
}

static void wr(const char *s, u64 n) { sys(1, 1, (long)s, (long)n, 0); }

static void wr_num(u64 v) {
  char tmp[24];
  int n = 0;
  if (v == 0) { wr("0", 1); return; }
  while (v) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
  while (n) wr(&tmp[--n], 1);
}

void _start(void) {
  wr("\nQEMU_BEGIN\n", 12);
  long pid = sys(57, 0, 0, 0, 0); // fork
  if (pid == 0) {
    char *argv[2];
    argv[0] = (char *)"/test";
    argv[1] = 0;
    sys(59, (long)"/test", (long)argv, 0, 0); // execve
    sys(60, 127, 0, 0, 0);                    // _exit(127)
  }
  int st = 0;
  sys(61, pid, (long)&st, 0, 0); // wait4
  unsigned code;
  if (st & 0x7f) code = 128u + (unsigned)(st & 0x7f);
  else code = (unsigned)((st >> 8) & 0xff);
  wr("QEMU_EXIT=", 10);
  wr_num(code);
  wr("\n", 1);
  sys(169, 0xfee1dead, 672274793, 0x4321fedc, 0); // reboot(LINUX_REBOOT_CMD_POWER_OFF)
  for (;;) {}
}
