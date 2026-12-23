#ifndef TASK_H
#define TASK_H

#define MAX_TASKS 8

void task_init(void);
int task_create(const char* name, void (*entry)(void));
unsigned int task_schedule(unsigned int current_esp);
void task_exit(void);
void task_list(void);
void task_run_demo(void);
void task_yield(void);
void task_wake_input(void);
void task_mark_waiting_input(int waiting);
void task_set_current_cr3(unsigned int cr3);

#endif
