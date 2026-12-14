#include <riscv.h>

//lab4 请补充你在lab4中的代码 2413157
/* ==================== 开始改代码 ==================== */
/*
 * void switch_to(struct context *from, struct context *to)
 *   a0 = from，a1 = to
 * 只保存/恢复被调用者保存寄存器 ra、sp、s0~s11（调用者保存寄存器已由 C 编译器
 * 在调用 switch_to 之前自行保存）。struct context 在 RV64 下每个字段 8 字节，
 * 偏移依次为 ra=0, sp=1, s0=2, ..., s11=13（单位 REGBYTES）。
 */
.text
.globl switch_to
switch_to:
    # 1. 保存当前线程现场到 from
    STORE ra, 0*REGBYTES(a0)
    STORE sp, 1*REGBYTES(a0)
    STORE s0, 2*REGBYTES(a0)
    STORE s1, 3*REGBYTES(a0)
    STORE s2, 4*REGBYTES(a0)
    STORE s3, 5*REGBYTES(a0)
    STORE s4, 6*REGBYTES(a0)
    STORE s5, 7*REGBYTES(a0)
    STORE s6, 8*REGBYTES(a0)
    STORE s7, 9*REGBYTES(a0)
    STORE s8, 10*REGBYTES(a0)
    STORE s9, 11*REGBYTES(a0)
    STORE s10, 12*REGBYTES(a0)
    STORE s11, 13*REGBYTES(a0)

    # 2. 从 to 恢复目标线程现场；此后 sp 已属于目标线程
    LOAD ra, 0*REGBYTES(a1)
    LOAD sp, 1*REGBYTES(a1)
    LOAD s0, 2*REGBYTES(a1)
    LOAD s1, 3*REGBYTES(a1)
    LOAD s2, 4*REGBYTES(a1)
    LOAD s3, 5*REGBYTES(a1)
    LOAD s4, 6*REGBYTES(a1)
    LOAD s5, 7*REGBYTES(a1)
    LOAD s6, 8*REGBYTES(a1)
    LOAD s7, 9*REGBYTES(a1)
    LOAD s8, 10*REGBYTES(a1)
    LOAD s9, 11*REGBYTES(a1)
    LOAD s10, 12*REGBYTES(a1)
    LOAD s11, 13*REGBYTES(a1)

    # 3. 跳到目标线程上次保存的 ra（新线程第一次运行时为 forkret）
    ret
/* ==================== 改代码结束 ==================== */
