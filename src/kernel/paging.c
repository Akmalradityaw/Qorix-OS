#include "paging.h"

#define PAGE_DIR_ENTRIES   1024
#define PAGE_TABLE_ENTRIES 1024
#define NUM_TABLES         4    /* 4 x 4 MB = 16 MB identity map */

static unsigned int kernel_page_dir[PAGE_DIR_ENTRIES] __attribute__((aligned(4096)));
static unsigned int kernel_tables[NUM_TABLES][PAGE_TABLE_ENTRIES] __attribute__((aligned(4096)));

static int user_space_used[MAX_USER_SPACES];
static unsigned int user_page_dirs[MAX_USER_SPACES][PAGE_DIR_ENTRIES] __attribute__((aligned(4096)));
static unsigned int user_page_tables[MAX_USER_SPACES][NUM_TABLES][PAGE_TABLE_ENTRIES] __attribute__((aligned(4096)));

static int paging_enabled = 0;

static inline void load_cr3(unsigned int pd_addr) {
    __asm__ volatile ("mov %0, %%cr3" : : "r"(pd_addr) : "memory");
}

static inline void enable_paging(void) {
    unsigned int cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80000000u;
    __asm__ volatile ("mov %0, %%cr0" : : "r"(cr0) : "memory");
}

void paging_init(void) {
    for (int s = 0; s < MAX_USER_SPACES; s++) {
        user_space_used[s] = 0;
    }

    for (int i = 0; i < PAGE_DIR_ENTRIES; i++) {
        kernel_page_dir[i] = PAGE_RW; /* Not present */
        for (int s = 0; s < MAX_USER_SPACES; s++) {
            user_page_dirs[s][i] = PAGE_RW;
        }
    }

    for (int t = 0; t < NUM_TABLES; t++) {
        for (int p = 0; p < PAGE_TABLE_ENTRIES; p++) {
            unsigned int phys = ((unsigned int)t * 0x400000u) + ((unsigned int)p * 0x1000u);
            /* Kernel space: Supervisor-only (tanpa PAGE_USER) */
            kernel_tables[t][p] = phys | PAGE_PRESENT | PAGE_RW;
            for (int s = 0; s < MAX_USER_SPACES; s++) {
                user_page_tables[s][t][p] = phys | PAGE_PRESENT | PAGE_RW;
            }
        }
        kernel_page_dir[t] = ((unsigned int)kernel_tables[t]) | PAGE_PRESENT | PAGE_RW;
        for (int s = 0; s < MAX_USER_SPACES; s++) {
            user_page_dirs[s][t] = ((unsigned int)user_page_tables[s][t]) | PAGE_PRESENT | PAGE_RW;
        }
    }

    load_cr3((unsigned int)kernel_page_dir);
    enable_paging();
    paging_enabled = 1;
}

void paging_switch_directory(unsigned int dir_phys) {
    load_cr3(dir_phys);
}

unsigned int paging_get_kernel_dir(void) {
    return (unsigned int)kernel_page_dir;
}

int paging_alloc_user_space(void) {
    for (int s = 0; s < MAX_USER_SPACES; s++) {
        if (!user_space_used[s]) {
            user_space_used[s] = 1;
            return s;
        }
    }
    return -1;
}

void paging_free_user_space(int slot) {
    if (slot < 0 || slot >= MAX_USER_SPACES) return;
    for (int t = 0; t < NUM_TABLES; t++) {
        user_page_dirs[slot][t] &= ~PAGE_USER;
        for (int p = 0; p < PAGE_TABLE_ENTRIES; p++) {
            user_page_tables[slot][t][p] &= ~PAGE_USER;
        }
    }
    user_space_used[slot] = 0;
}

unsigned int paging_setup_user_dir_slot(int slot, unsigned int code_addr, unsigned int stack_addr) {
    if (slot < 0 || slot >= MAX_USER_SPACES) return paging_get_kernel_dir();

    /* Reset ke supervisor-only */
    for (int t = 0; t < NUM_TABLES; t++) {
        user_page_dirs[slot][t] &= ~PAGE_USER;
        for (int p = 0; p < PAGE_TABLE_ENTRIES; p++) {
            user_page_tables[slot][t][p] &= ~PAGE_USER;
        }
    }

    unsigned int addrs[2] = { code_addr, stack_addr };
    for (int i = 0; i < 2; i++) {
        unsigned int pd_idx = (addrs[i] >> 22) & 0x3FFu;
        unsigned int pt_idx = (addrs[i] >> 12) & 0x3FFu;
        if (pd_idx < NUM_TABLES) {
            user_page_dirs[slot][pd_idx] |= PAGE_USER;
            user_page_tables[slot][pd_idx][pt_idx] |= PAGE_USER;
        }
    }

    return (unsigned int)user_page_dirs[slot];
}

int paging_is_enabled(void) {
    return paging_enabled;
}

unsigned int paging_mapped_mb(void) {
    return NUM_TABLES * 4;
}
