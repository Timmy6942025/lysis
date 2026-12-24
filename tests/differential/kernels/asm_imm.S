// asm_imm.S: hand-written x86-64 assembly exercising immediate-form encodings
// (add/sub/and/or/xor/cmp $imm8/$imm32, shift/rotate $imm, imul $imm, mov $imm)
// and jumping over a small switch. Prints a 16-hex-digit digest to stdout.
#if defined(__APPLE__)
#define SYS_WRITE 0x2000004
#define SYS_EXIT  0x2000001
#else
#define SYS_WRITE 1
#define SYS_EXIT  60
#endif
.text
.globl _start
_start:
    xor %r12, %r12
    movabs $0x123456789abcdef0, %rax
    add $0x7f, %rax
    sub $0x21, %rax
    and $0x7fffffff, %rax
    or $0x8000, %rax
    xor $0x5555, %rax
    mov %rax, %r12
    shl $7, %rax
    shr $3, %rax
    sar $2, %rax
    rol $9, %rax
    ror $5, %rax
    imul $13, %rax, %rax
    xor %r12, %rax
    mov %rax, %r12
    movabs $0x8000000000000001, %rbx
    add $1, %rbx
    sbb $0, %rbx
    adc $0x1234, %rbx
    sub $0x100, %rbx
    mov %rbx, %rcx
    add %r12, %rcx
    mov %rcx, %r12
    // 8-bit and 16-bit immediates
    mov $0xfe, %al
    add $3, %al
    adc $0, %al
    xor $0x55, %al
    rol $3, %al
    movzbl %al, %edx
    add %rdx, %r12
    mov $0x8001, %ax
    add $0x7fff, %ax
    sub $1, %ax
    ror $5, %ax
    movzwl %ax, %edx
    xor %rdx, %r12
    // cmp imm + conditional branch + cmov
    cmp $0x1234, %r12
    cmova %r12, %r12
    jbe 1f
    add $0x101, %r12
1:  sub $0x20, %r12
    // print r12 as 16 hex digits + newline
    sub $48, %rsp
    lea (%rsp), %rdi
    mov $16, %ecx
    mov %r12, %rdx
    mov %r12, %r13
2:  rol $4, %rdx
    mov %dl, %sil
    and $0xf, %esi
    cmp $10, %esi
    jb 3f
    add $('a'-10), %esi
    jmp 4f
3:  add $'0', %esi
4:  mov %sil, (%rdi)
    inc %rdi
    dec %ecx
    jnz 2b
    movb $'\n', (%rdi)
    mov $SYS_WRITE, %rax
    mov $1, %rdi
    lea (%rsp), %rsi
    mov $17, %rdx
    syscall
    mov $SYS_EXIT, %rax
    xor %rdi, %rdi
    syscall
