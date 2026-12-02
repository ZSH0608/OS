#include <default_pmm.h>
#include <defs.h>
#include <error.h>
#include <kmalloc.h>
#include <memlayout.h>
#include <mmu.h>
#include <pmm.h>
#include <sbi.h>
#include <dtb.h>
#include <stdio.h>
#include <string.h>
#include <sync.h>
#include <vmm.h>
#include <riscv.h>

// virtual address of physical page array
struct Page *pages;
// amount of physical memory (in pages)
size_t npage = 0;
// The kernel image is mapped at VA=KERNBASE and PA=info.base
uint_t va_pa_offset;
// memory starts at 0x80000000 in RISC-V
const size_t nbase = DRAM_BASE / PGSIZE;

// virtual address of boot-time page directory
pde_t *boot_pgdir_va = NULL;
// physical address of boot-time page directory
uintptr_t boot_pgdir_pa;

// physical memory management
const struct pmm_manager *pmm_manager;

static void check_alloc_page(void);
static void check_pgdir(void);
static void check_boot_pgdir(void);

// init_pmm_manager - initialize a pmm_manager instance
static void init_pmm_manager(void)
{
    pmm_manager = &default_pmm_manager;
    cprintf("memory management: %s\n", pmm_manager->name);
    pmm_manager->init();
}

// init_memmap - call pmm->init_memmap to build Page struct for free memory
static void init_memmap(struct Page *base, size_t n)
{
    pmm_manager->init_memmap(base, n);
}

// alloc_pages - call pmm->alloc_pages to allocate a continuous n*PAGESIZE
// memory
struct Page *alloc_pages(size_t n)
{
    struct Page *page = NULL;
    bool intr_flag;
    local_intr_save(intr_flag);
    {
        page = pmm_manager->alloc_pages(n);
    }
    local_intr_restore(intr_flag);
    return page;
}

// free_pages - call pmm->free_pages to free a continuous n*PAGESIZE memory
void free_pages(struct Page *base, size_t n)
{
    bool intr_flag;
    local_intr_save(intr_flag);
    {
        pmm_manager->free_pages(base, n);
    }
    local_intr_restore(intr_flag);
}

// nr_free_pages - call pmm->nr_free_pages to get the size (nr*PAGESIZE)
// of current free memory
size_t nr_free_pages(void)
{
    size_t ret;
    bool intr_flag;
    local_intr_save(intr_flag);
    {
        ret = pmm_manager->nr_free_pages();
    }
    local_intr_restore(intr_flag);
    return ret;
}

//lab2 请补充你在lab2中的代码 2413157
/* ==================== 开始改代码 ==================== */
/*
 * page_init - 探测物理内存、布置 Page 描述符数组、把空闲区交给 pmm_manager
 *  1. 设置虚实偏移 va_pa_offset（内核虚拟地址 = 物理地址 + 偏移）；
 *  2. 通过设备树(DTB)得到物理内存的起始地址与大小；
 *  3. 由于内核只线性映射了 [KERNBASE, KERNTOP)，可管理的物理内存上限
 *     为 KERNTOP 对应的物理地址，超出部分直接截断；
 *  4. 在内核镜像 end 之后按页对齐放置 pages[] 数组，并先全部标记为保留；
 *  5. pages[] 之后第一个完整页起，到内存末尾，作为空闲内存注册给分配器。
 */
static void page_init(void)
{
    // 1. 虚实映射偏移（0xFFFFFFFF40000000）
    va_pa_offset = PHYSICAL_MEMORY_OFFSET;

    // 2. 从设备树读取物理内存范围
    uint64_t mem_begin = get_memory_base();
    uint64_t mem_size = get_memory_size();
    if (mem_size == 0)
    {
        panic("DTB memory info not available");
    }
    uint64_t mem_end = mem_begin + mem_size;

    cprintf("physcial memory map:\n");
    cprintf("  memory: 0x%016lx, [0x%016lx, 0x%016lx].\n", mem_size, mem_begin,
            mem_end - 1);

    // 3. 只能管理被内核线性映射覆盖的物理内存
    uint64_t maxpa = mem_end;
    if (maxpa > KERNTOP - va_pa_offset)
    {
        maxpa = KERNTOP - va_pa_offset;
    }

    extern char end[];

    // npage 表示从物理地址 0 开始计的页号上限，真正有描述符的页从 nbase 开始
    npage = maxpa / PGSIZE;
    // 4. pages[] 紧接内核镜像末尾（页对齐）
    pages = (struct Page *)ROUNDUP((void *)end, PGSIZE);

    for (size_t i = 0; i < npage - nbase; i++)
    {
        SetPageReserved(pages + i); // 先全部标记为保留，避免被误分配
    }

    // 5. pages[] 数组之后的第一个空闲物理地址
    uintptr_t freemem = PADDR((uintptr_t)pages + sizeof(struct Page) * (npage - nbase));

    mem_begin = ROUNDUP(freemem, PGSIZE);
    mem_end = ROUNDDOWN(maxpa, PGSIZE);
    if (freemem < mem_end)
    {
        // 把 [mem_begin, mem_end) 交给 Best-Fit 分配器
        init_memmap(pa2page(mem_begin), (mem_end - mem_begin) / PGSIZE);
    }
}
/* ==================== 改代码结束 ==================== */

// boot_map_segment - setup&enable the paging mechanism
// parameters
//  la:   linear address of this memory need to map (after x86 segment map)
//  size: memory size
//  pa:   physical address of this memory
//  perm: permission of this memory
static void boot_map_segment(pde_t *pgdir, uintptr_t la, size_t size,
                             uintptr_t pa, uint32_t perm)
{
    assert(PGOFF(la) == PGOFF(pa));
    size_t n = ROUNDUP(size + PGOFF(la), PGSIZE) / PGSIZE;
    la = ROUNDDOWN(la, PGSIZE);
    pa = ROUNDDOWN(pa, PGSIZE);
    for (; n > 0; n--, la += PGSIZE, pa += PGSIZE)
    {
        pte_t *ptep = get_pte(pgdir, la, 1);
        assert(ptep != NULL);
        *ptep = pte_create(pa >> PGSHIFT, PTE_V | perm);
    }
}

// boot_alloc_page - allocate one page using pmm->alloc_pages(1)
// return value: the kernel virtual address of this allocated page
// note: this function is used to get the memory for PDT(Page Directory
// Table)&PT(Page Table)
static void *boot_alloc_page(void)
{
    struct Page *p = alloc_page();
    if (p == NULL)
    {
        panic("boot_alloc_page failed.\n");
    }
    return page2kva(p);
}

// pmm_init - setup a pmm to manage physical memory, build PDT&PT to setup
// paging mechanism
//         - check the correctness of pmm & paging mechanism, print PDT&PT
void pmm_init(void)
{
    // We need to alloc/free the physical memory (granularity is 4KB or other
    // size).
    // So a framework of physical memory manager (struct pmm_manager)is defined
    // in pmm.h
    // First we should init a physical memory manager(pmm) based on the
    // framework.
    // Then pmm can alloc/free the physical memory.
    // Now the first_fit/best_fit/worst_fit/buddy_system pmm are available.
    init_pmm_manager();

    // detect physical memory space, reserve already used memory,
    // then use pmm->init_memmap to create free page list
    page_init();

    // use pmm->check to verify the correctness of the alloc/free function in a
    // pmm
    check_alloc_page();

    // create boot_pgdir, an initial page directory(Page Directory Table, PDT)
    extern char boot_page_table_sv39[];
    boot_pgdir_va = (pte_t *)boot_page_table_sv39;
    boot_pgdir_pa = PADDR(boot_pgdir_va);

    check_pgdir();

    static_assert(KERNBASE % PTSIZE == 0 && KERNTOP % PTSIZE == 0);

    // now the basic virtual memory map(see memalyout.h) is established.
    // check the correctness of the basic virtual memory map.
    check_boot_pgdir();

    kmalloc_init();
}

// get_pte - get pte and return the kernel virtual address of this pte for la
//        - if the PT contians this pte didn't exist, alloc a page for PT
// parameter:
//  pgdir:  the kernel virtual base address of PDT
//  la:     the linear address need to map
//  create: a logical value to decide if alloc a page for PT
// return vaule: the kernel virtual address of this pte
pte_t *get_pte(pde_t *pgdir, uintptr_t la, bool create)
{
    pde_t *pdep1 = &pgdir[PDX1(la)];
    if (!(*pdep1 & PTE_V))
    {
        struct Page *page;
        if (!create || (page = alloc_page()) == NULL)
        {
            return NULL;
        }
        set_page_ref(page, 1);
        uintptr_t pa = page2pa(page);
        memset(KADDR(pa), 0, PGSIZE);
        /* ==================== 开始改代码 ==================== */
        /* 2413157 环境兼容：RISC-V 规范要求非叶页表项的 U/R/W/X/A/D 必须为 0，
         * 新版 QEMU 会严格检查，带 PTE_U 的中间项会导致页表行走失败（缺页），
         * 因此中间级页表项只设置 V 位 */
        *pdep1 = pte_create(page2ppn(page), PTE_V);
        /* ==================== 改代码结束 ==================== */
    }

    pde_t *pdep0 = &((pde_t *)KADDR(PDE_ADDR(*pdep1)))[PDX0(la)];
    if (!(*pdep0 & PTE_V))
    {
        struct Page *page;
        if (!create || (page = alloc_page()) == NULL)
        {
            return NULL;
        }
        set_page_ref(page, 1);
        uintptr_t pa = page2pa(page);
        memset(KADDR(pa), 0, PGSIZE);
        /* ==================== 开始改代码 ==================== */
        /* 2413157 环境兼容：同上，非叶页表项只设置 V 位 */
        *pdep0 = pte_create(page2ppn(page), PTE_V);
        /* ==================== 改代码结束 ==================== */
    }
    return &((pte_t *)KADDR(PDE_ADDR(*pdep0)))[PTX(la)];
}

// get_page - get related Page struct for linear address la using PDT pgdir
struct Page *get_page(pde_t *pgdir, uintptr_t la, pte_t **ptep_store)
{
    pte_t *ptep = get_pte(pgdir, la, 0);
    if (ptep_store != NULL)
    {
        *ptep_store = ptep;
    }
    if (ptep != NULL && *ptep & PTE_V)
    {
        return pte2page(*ptep);
    }
    return NULL;
}

// page_remove_pte - free an Page sturct which is related linear address la
//                - and clean(invalidate) pte which is related linear address la
// note: PT is changed, so the TLB need to be invalidate
static inline void page_remove_pte(pde_t *pgdir, uintptr_t la, pte_t *ptep)
{
    if (*ptep & PTE_V)
    {
        struct Page *page = pte2page(*ptep);
        page_ref_dec(page);
        if (page_ref(page) == 0)
        {
            free_page(page);
        }
        *ptep = 0;
        tlb_invalidate(pgdir, la);
    }
}

void unmap_range(pde_t *pgdir, uintptr_t start, uintptr_t end)
{
    assert(start % PGSIZE == 0 && end % PGSIZE == 0);
    assert(USER_ACCESS(start, end));

    do
    {
        pte_t *ptep = get_pte(pgdir, start, 0);
        if (ptep == NULL)
        {
            start = ROUNDDOWN(start + PTSIZE, PTSIZE);
            continue;
        }
        if (*ptep != 0)
        {
            page_remove_pte(pgdir, start, ptep);
        }
        start += PGSIZE;
    } while (start != 0 && start < end);
}

void exit_range(pde_t *pgdir, uintptr_t start, uintptr_t end)
{
    assert(start % PGSIZE == 0 && end % PGSIZE == 0);
    assert(USER_ACCESS(start, end));

    uintptr_t d1start, d0start;
    int free_pt, free_pd0;
    pde_t *pd0, *pt, pde1, pde0;
    d1start = ROUNDDOWN(start, PDSIZE);
    d0start = ROUNDDOWN(start, PTSIZE);
    do
    {
        // level 1 page directory entry
        pde1 = pgdir[PDX1(d1start)];
        // if there is a valid entry, get into level 0
        // and try to free all page tables pointed to by
        // all valid entries in level 0 page directory,
        // then try to free this level 0 page directory
        // and update level 1 entry
        if (pde1 & PTE_V)
        {
            pd0 = page2kva(pde2page(pde1));
            // try to free all page tables
            free_pd0 = 1;
            do
            {
                pde0 = pd0[PDX0(d0start)];
                if (pde0 & PTE_V)
                {
                    pt = page2kva(pde2page(pde0));
                    // try to free page table
                    free_pt = 1;
                    for (int i = 0; i < NPTEENTRY; i++)
                        if (pt[i] & PTE_V)
                        {
                            free_pt = 0;
                            break;
                        }
                    // free it only when all entry are already invalid
                    if (free_pt)
                    {
                        free_page(pde2page(pde0));
                        pd0[PDX0(d0start)] = 0;
                    }
                }
                else
                    free_pd0 = 0;
                d0start += PTSIZE;
            } while (d0start != 0 && d0start < d1start + PDSIZE && d0start < end);
            // free level 0 page directory only when all pde0s in it are already invalid
            if (free_pd0)
            {
                free_page(pde2page(pde1));
                pgdir[PDX1(d1start)] = 0;
            }
        }
        d1start += PDSIZE;
        d0start = d1start;
    } while (d1start != 0 && d1start < end);
}


//lab5 function3 2412888
/* ==================== 开始改代码 ==================== */
/*
 * copy_range - 把进程 A 页表 from 中 [start, end) 范围内的用户页复制到进程 B 的页表 to
 * 调用链：do_fork -> copy_mm -> dup_mmap -> copy_range
 *  - 以页为单位遍历；若 A 的某个二级页表都不存在，直接跳到下一个 PTSIZE 边界；
 *  - share=false：为 B 分配新物理页，整页 memcpy 内容，再按 A 的用户权限映射到 B；
 *  - share=true （COW 写时复制，lab5 challenge）：
 *      可写页 -> 父、子双方 PTE 都去掉 PTE_W 并加 PTE_COW，共享同一物理页；
 *      只读页 -> 直接共享同一物理页（不加 COW，永远不触发写缺页）。
 *    真正的页复制推迟到任一方首次写入，由缺页处理 do_pgfault 完成。
 */
int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end,
               bool share)
{
    assert(start % PGSIZE == 0 && end % PGSIZE == 0);
    assert(USER_ACCESS(start, end));
    do
    {
        // 在 A 的页表中查找 start 对应的 PTE（不创建）
        pte_t *ptep = get_pte(from, start, 0), *nptep;
        if (ptep == NULL)
        {
            // 整个页表缺失，跳到下一个页表覆盖的区间
            start = ROUNDDOWN(start + PTSIZE, PTSIZE);
            continue;
        }
        if (*ptep & PTE_V)
        {
            uint32_t perm = (*ptep & PTE_USER);  // 继承 A 的用户权限位（含 PTE_V）
            struct Page *page = pte2page(*ptep); // A 中的物理页
            assert(page != NULL);

            if (share)
            {
                // COW：父子共享同一物理页。可写页去写权限 + 打 COW 标记，
                // 只读页保持只读直接共享（不加 COW，避免写只读页被误当成 COW）。
                if (perm & PTE_W)
                {
                    perm = (perm & ~PTE_W) | PTE_COW;
                    // 父进程 PTE 必须同步去写，否则父进程写不会触发缺页复制
                    *ptep = pte_create(page2ppn(page), PTE_V | perm);
                    tlb_invalidate(from, start);
                }
                // 子进程映射到同一物理页（page_insert 内部使 page->ref +1）
                if (page_insert(to, page, start, perm) != 0)
                {
                    return -E_NO_MEM;
                }
            }
            else
            {
                // 直接复制：为 B 分配新物理页并整页复制
                pte_t *nptep;
                if ((nptep = get_pte(to, start, 1)) == NULL)
                {
                    return -E_NO_MEM;
                }
                struct Page *npage = alloc_page(); // 为 B 新分配的物理页
                if (npage == NULL)
                {
                    return -E_NO_MEM;
                }
                int ret = 0;
                // 通过内核虚拟地址访问两块物理页，整页复制内容
                memcpy(page2kva(npage), page2kva(page), PGSIZE);
                // 在 B 中建立 start -> npage 的映射
                ret = page_insert(to, npage, start, perm);
                if (ret != 0)
                {
                    free_page(npage);
                    return ret;
                }
            }
        }
        start += PGSIZE;
    } while (start != 0 && start < end);
    return 0;
}
/* ==================== 改代码结束 ==================== */

//lab4 请补充你在lab4中的代码 2413157
/* ==================== 开始改代码 ==================== */
/*
 * page_remove_pte 已在上方以 static inline 形式给出（引用计数减一，
 * 为 0 时释放物理页，清空 PTE 并刷新该地址的 TLB），这里直接复用。
 */

/* page_remove - 删除线性地址 la 上的映射（若不存在则什么都不做，幂等） */
void page_remove(pde_t *pgdir, uintptr_t la)
{
    // 只查找不创建：没有页表就说明本来就没有映射
    pte_t *ptep = get_pte(pgdir, la, 0);
    if (ptep != NULL)
    {
        page_remove_pte(pgdir, la, ptep);
    }
}

/*
 * page_insert - 建立/更新 la -> page 的映射，权限为 perm
 * 返回 0 表示成功；中间页表无法分配时返回 -E_NO_MEM。
 * 关键点：先给新页 ref+1，再处理旧映射，这样即使「同一页重映射」
 * 也不会因为先减到 0 而把正在使用的页释放掉。
 */
int page_insert(pde_t *pgdir, struct Page *page, uintptr_t la, uint32_t perm)
{
    // 取得 la 对应的末级 PTE，缺失的中间页表会被创建
    pte_t *ptep = get_pte(pgdir, la, 1);
    if (ptep == NULL)
    {
        return -E_NO_MEM;
    }
    page_ref_inc(page);
    if (*ptep & PTE_V)
    {
        struct Page *p = pte2page(*ptep);
        if (p == page)
        {
            // 同一物理页只是更新权限，抵消刚才多加的引用
            page_ref_dec(page);
        }
        else
        {
            // 原来映射到别的物理页，先撤销旧映射
            page_remove_pte(pgdir, la, ptep);
        }
    }
    // 写入新 PTE（pte_create 会自动加上 PTE_V），并刷新 TLB
    *ptep = pte_create(page2ppn(page), PTE_V | perm);
    tlb_invalidate(pgdir, la);
    return 0;
}
/* ==================== 改代码结束 ==================== */


// invalidate a TLB entry, but only if the page tables being
// edited are the ones currently in use by the processor.
void tlb_invalidate(pde_t *pgdir, uintptr_t la)
{
    asm volatile("sfence.vma %0" : : "r"(la));
}

// pgdir_alloc_page - call alloc_page & page_insert functions to
//                  - allocate a page size memory & setup an addr map
//                  - pa<->la with linear address la and the PDT pgdir
struct Page *pgdir_alloc_page(pde_t *pgdir, uintptr_t la, uint32_t perm)
{
    struct Page *page = alloc_page();
    if (page != NULL)
    {
        if (page_insert(pgdir, page, la, perm) != 0)
        {
            free_page(page);
            return NULL;
        }
        // swap_map_swappable(check_mm_struct, la, page, 0);
        page->pra_vaddr = la;
        assert(page_ref(page) == 1);
        // cprintf("get No. %d  page: pra_vaddr %x, pra_link.prev %x,
        // pra_link_next %x in pgdir_alloc_page\n", (page-pages),
        // page->pra_vaddr,page->pra_page_link.prev,
        // page->pra_page_link.next);
    }

    return page;
}

static void check_alloc_page(void)
{
    pmm_manager->check();
    cprintf("check_alloc_page() succeeded!\n");
}

static void check_pgdir(void)
{
    // assert(npage <= KMEMSIZE / PGSIZE);
    // The memory starts at 2GB in RISC-V
    // so npage is always larger than KMEMSIZE / PGSIZE
    size_t nr_free_store;

    nr_free_store = nr_free_pages();

    assert(npage <= KERNTOP / PGSIZE);
    assert(boot_pgdir_va != NULL && (uint32_t)PGOFF(boot_pgdir_va) == 0);
    assert(get_page(boot_pgdir_va, 0x0, NULL) == NULL);

    struct Page *p1, *p2;
    p1 = alloc_page();
    assert(page_insert(boot_pgdir_va, p1, 0x0, 0) == 0);

    pte_t *ptep;
    assert((ptep = get_pte(boot_pgdir_va, 0x0, 0)) != NULL);
    assert(pte2page(*ptep) == p1);
    assert(page_ref(p1) == 1);

    ptep = (pte_t *)KADDR(PDE_ADDR(boot_pgdir_va[0]));
    ptep = (pte_t *)KADDR(PDE_ADDR(ptep[0])) + 1;
    assert(get_pte(boot_pgdir_va, PGSIZE, 0) == ptep);

    p2 = alloc_page();
    assert(page_insert(boot_pgdir_va, p2, PGSIZE, PTE_U | PTE_W) == 0);
    assert((ptep = get_pte(boot_pgdir_va, PGSIZE, 0)) != NULL);
    assert(*ptep & PTE_U);
    assert(*ptep & PTE_W);
    /* ==================== 开始改代码 ==================== */
    /* 2413157 环境兼容：非叶页表项不再携带 PTE_U，改为检查它确实是指向下一级的非叶项 */
    assert((boot_pgdir_va[0] & PTE_V) && !(boot_pgdir_va[0] & (PTE_R | PTE_W | PTE_X | PTE_U)));
    /* ==================== 改代码结束 ==================== */
    assert(page_ref(p2) == 1);

    assert(page_insert(boot_pgdir_va, p1, PGSIZE, 0) == 0);
    assert(page_ref(p1) == 2);
    assert(page_ref(p2) == 0);
    assert((ptep = get_pte(boot_pgdir_va, PGSIZE, 0)) != NULL);
    assert(pte2page(*ptep) == p1);
    assert((*ptep & PTE_U) == 0);

    page_remove(boot_pgdir_va, 0x0);
    assert(page_ref(p1) == 1);
    assert(page_ref(p2) == 0);

    page_remove(boot_pgdir_va, PGSIZE);
    assert(page_ref(p1) == 0);
    assert(page_ref(p2) == 0);

    assert(page_ref(pde2page(boot_pgdir_va[0])) == 1);

    pde_t *pd1 = boot_pgdir_va, *pd0 = page2kva(pde2page(boot_pgdir_va[0]));
    free_page(pde2page(pd0[0]));
    free_page(pde2page(pd1[0]));
    boot_pgdir_va[0] = 0;
    flush_tlb();

    assert(nr_free_store == nr_free_pages());

    cprintf("check_pgdir() succeeded!\n");
}

static void check_boot_pgdir(void)
{
    size_t nr_free_store;
    pte_t *ptep;
    int i;

    nr_free_store = nr_free_pages();

    for (i = ROUNDDOWN(KERNBASE, PGSIZE); i < npage * PGSIZE; i += PGSIZE)
    {
        assert((ptep = get_pte(boot_pgdir_va, (uintptr_t)KADDR(i), 0)) != NULL);
        assert(PTE_ADDR(*ptep) == i);
    }

    assert(boot_pgdir_va[0] == 0);

    struct Page *p;
    p = alloc_page();
    assert(page_insert(boot_pgdir_va, p, 0x100, PTE_W | PTE_R) == 0);
    assert(page_ref(p) == 1);
    assert(page_insert(boot_pgdir_va, p, 0x100 + PGSIZE, PTE_W | PTE_R) == 0);
    assert(page_ref(p) == 2);

    const char *str = "ucore: Hello world!!";
    strcpy((void *)0x100, str);
    assert(strcmp((void *)0x100, (void *)(0x100 + PGSIZE)) == 0);

    *(char *)(page2kva(p) + 0x100) = '\0';
    assert(strlen((const char *)0x100) == 0);

    pde_t *pd1 = boot_pgdir_va, *pd0 = page2kva(pde2page(boot_pgdir_va[0]));
    free_page(p);
    free_page(pde2page(pd0[0]));
    free_page(pde2page(pd1[0]));
    boot_pgdir_va[0] = 0;
    flush_tlb();

    assert(nr_free_store == nr_free_pages());

    cprintf("check_boot_pgdir() succeeded!\n");
}

// perm2str - use string 'u,r,w,-' to present the permission
static const char *perm2str(int perm)
{
    static char str[4];
    str[0] = (perm & PTE_U) ? 'u' : '-';
    str[1] = 'r';
    str[2] = (perm & PTE_W) ? 'w' : '-';
    str[3] = '\0';
    return str;
}

// get_pgtable_items - In [left, right] range of PDT or PT, find a continuous
// linear addr space
//                  - (left_store*X_SIZE~right_store*X_SIZE) for PDT or PT
//                  - X_SIZE=PTSIZE=4M, if PDT; X_SIZE=PGSIZE=4K, if PT
// paramemters:
//  left:        no use ???
//  right:       the high side of table's range
//  start:       the low side of table's range
//  table:       the beginning addr of table
//  left_store:  the pointer of the high side of table's next range
//  right_store: the pointer of the low side of table's next range
//  return value: 0 - not a invalid item range, perm - a valid item range with
//  perm permission
static int get_pgtable_items(size_t left, size_t right, size_t start,
                             uintptr_t *table, size_t *left_store,
                             size_t *right_store)
{
    if (start >= right)
    {
        return 0;
    }
    while (start < right && !(table[start] & PTE_V))
    {
        start++;
    }
    if (start < right)
    {
        if (left_store != NULL)
        {
            *left_store = start;
        }
        int perm = (table[start++] & PTE_USER);
        while (start < right && (table[start] & PTE_USER) == perm)
        {
            start++;
        }
        if (right_store != NULL)
        {
            *right_store = start;
        }
        return perm;
    }
    return 0;
}

//lab5 sys_pgdir 2413157
/* ==================== 开始改代码 ==================== */
/*
 * print_pgdir - 打印当前正在使用的 Sv39 三级页表（供 SYS_pgdir 使用）
 *  - 根页表物理地址直接从 satp 寄存器读取，因此打印的就是当前进程的页表；
 *  - 第 2 级（1GiB）/第 1 级（2MiB）表项若带 R/W/X 位则是大页叶子，直接打印；
 *    否则向下一级递归；
 *  - 第 0 级（4KiB）使用 get_pgtable_items 把权限相同的连续 PTE 合并成一段输出。
 */
#define PGDIR_VA_SIGN_EXT(va) \
    (((va) & (1UL << 38)) ? ((va) | 0xFFFFFF8000000000UL) : (va))
#define PTE_IS_LEAF(pte) ((pte) & (PTE_R | PTE_W | PTE_X))

void print_pgdir(void)
{
    // satp 低 44 位是根页表的物理页号
    pde_t *pgdir = KADDR((read_csr(satp) & SATP64_PPN) << PGSHIFT);
    cprintf("-------------------- BEGIN --------------------\n");
    for (size_t i = 0; i < NPDEENTRY; i++)
    {
        pde_t pde1 = pgdir[i];
        if (!(pde1 & PTE_V))
        {
            continue;
        }
        uintptr_t va1 = PGDIR_VA_SIGN_EXT((uintptr_t)i << PDX1SHIFT);
        if (PTE_IS_LEAF(pde1))
        {
            // 1GiB 大页（例如内核高半区的线性映射）
            cprintf("PDE1(%03lx) %016lx-%016lx %016lx %s (1G leaf)\n", i, va1,
                    va1 + PDSIZE, (uintptr_t)PDSIZE, perm2str(pde1 & PTE_USER));
            continue;
        }
        cprintf("PDE1(%03lx) %016lx-%016lx %016lx\n", i, va1, va1 + PDSIZE,
                (uintptr_t)PDSIZE);
        pde_t *pd0 = (pde_t *)KADDR(PDE_ADDR(pde1));
        for (size_t j = 0; j < NPDEENTRY; j++)
        {
            pde_t pde0 = pd0[j];
            if (!(pde0 & PTE_V))
            {
                continue;
            }
            uintptr_t va0 = va1 + ((uintptr_t)j << PDX0SHIFT);
            if (PTE_IS_LEAF(pde0))
            {
                // 2MiB 大页
                cprintf("  |-- PDE0(%03lx) %016lx-%016lx %016lx %s (2M leaf)\n", j,
                        va0, va0 + PTSIZE, (uintptr_t)PTSIZE, perm2str(pde0 & PTE_USER));
                continue;
            }
            cprintf("  |-- PDE0(%03lx) %016lx-%016lx %016lx\n", j, va0,
                    va0 + PTSIZE, (uintptr_t)PTSIZE);
            pte_t *pt = (pte_t *)KADDR(PDE_ADDR(pde0));
            size_t left, right = 0;
            int perm;
            // 合并权限相同的连续 4KiB 页映射，逐段输出
            while ((perm = get_pgtable_items(0, NPTEENTRY, right, pt, &left, &right)) != 0)
            {
                cprintf("  |   |-- PTE(%05lx) %016lx-%016lx %016lx %s\n", right - left,
                        va0 + left * PGSIZE, va0 + right * PGSIZE,
                        (right - left) * PGSIZE, perm2str(perm));
            }
        }
    }
    cprintf("--------------------- END ---------------------\n");
}
/* ==================== 改代码结束 ==================== */
