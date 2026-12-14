#include <mmu.h>
#include <memlayout.h>

    .section .text,"ax",%progbits
    .globl kern_entry
kern_entry:
    # a0: hartid
    # a1: dtb physical address
    # save hartid and dtb address
    la t0, boot_hartid
    sd a0, 0(t0)
    la t0, boot_dtb
    sd a1, 0(t0)
    # t0 := 三级页表的虚拟地址
    lui     t0, %hi(boot_page_table_sv39)
    # t1 := 0xffffffff40000000 即虚实映射偏移量
    li      t1, 0xffffffffc0000000 - 0x80000000
    # t0 减去虚实映射偏移量 0xffffffff40000000，变为三级页表的物理地址
    sub     t0, t0, t1
    # t0 >>= 12，变为三级页表的物理页号
    srli    t0, t0, 12

    # t1 := 8 << 60，设置 satp 的 MODE 字段为 Sv39
    li      t1, 8 << 60
    # 将刚才计算出的预设三级页表物理页号附加到 satp 中
    or      t0, t0, t1
    # 将算出的 t0(即新的MODE|页表基址物理页号) 覆盖到 satp 中
    csrw    satp, t0
    # 使用 sfence.vma 指令刷新 TLB
    sfence.vma
    /* ==================== 开始改代码 ==================== */
    /*
     * 2413157（移植自 lab4）：开启 Sv39 后 PC 仍是物理地址 0x80200xxx，
     * 新版 QEMU 会严格按页表取指，因此必须立刻跳到对应的高半区虚拟地址，
     * 跳转前的这几条指令依赖下方页表中的 0x80000000 恒等映射才能取指。
     */
    lui     t0, %hi(.Lvirt_entry)
    addi    t0, t0, %lo(.Lvirt_entry)
    jr      t0
.Lvirt_entry:
    /* ==================== 改代码结束 ==================== */
    # 从此，我们给内核搭建出了一个完美的虚拟内存空间！
    #nop # 可能映射的位置有些bug。。插入一个nop
    
    # 我们在虚拟内存空间中：随意将 sp 设置为虚拟地址！
    /* ==================== 开始改代码 ==================== */
    /* 2413157：用 lui+addi 精确设置 sp，不依赖 bootstacktop 低 12 位恰好为 0 */
    lui t1, %hi(bootstacktop)
    addi t1, t1, %lo(bootstacktop)
    mv sp, t1
    /* ==================== 改代码结束 ==================== */

    # 我们在虚拟内存空间中：随意跳转到虚拟地址！
    # 跳转到 kern_init
    lui t0, %hi(kern_init)
    addi t0, t0, %lo(kern_init)
    jr t0

.section .data
    # .align 2^12
    .align PGSHIFT
    .global bootstack
bootstack:
    .space KSTACKSIZE
    .global bootstacktop
bootstacktop:

.section .data
    # 由于我们要把这个页表放到一个页里面，因此必须 12 位对齐
    .align PGSHIFT
    .global boot_page_table_sv39
# 分配 4KiB 内存给预设的三级页表
boot_page_table_sv39:
    # 0xffffffff_c0000000 map to 0x80000000 (1G)
    /* ==================== 开始改代码 ==================== */
    /*
     * 2413157（移植自 lab4）：Sv39 根页表两个 1GiB 大页
     *  - VPN2=2  ：VA 0x80000000 恒等映射到 PA 0x80000000，保证开启分页到跳转之间能取指；
     *    该项不带 PTE_U，且位于 USERTOP(0x80000000) 之上，不会与用户地址空间冲突；
     *  - VPN2=511：VA 0xffffffffc0000000 映射到 PA 0x80000000（内核高半区）。
     */
    .zero 8 * 2
    .quad (0x80000 << 10) | 0xcf # VRWXAD, identity 0x80000000
    .zero 8 * (511 - 3)
    # 设置最后一个页表项，PPN=0x80000，标志位 VRWXAD 均为 1
    .quad (0x80000 << 10) | 0xcf # VRWXAD, high half
    /* ==================== 改代码结束 ==================== */
    .global boot_hartid
boot_hartid:
    .quad 0
    .global boot_dtb
boot_dtb:
    .quad 0
