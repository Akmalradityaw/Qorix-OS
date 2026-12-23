#ifndef PAGING_H
#define PAGING_H

#define PAGE_PRESENT 0x01u
#define PAGE_RW      0x02u
#define PAGE_USER    0x04u

#define MAX_USER_SPACES 4

void paging_init(void);
int paging_is_enabled(void);
unsigned int paging_mapped_mb(void);
void paging_switch_directory(unsigned int dir_phys);
unsigned int paging_get_kernel_dir(void);
int paging_alloc_user_space(void);
void paging_free_user_space(int slot);
unsigned int paging_setup_user_dir_slot(int slot, unsigned int code_addr, unsigned int stack_addr);

#endif
