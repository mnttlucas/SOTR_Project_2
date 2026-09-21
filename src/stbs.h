#ifndef STBS_H
#define STBS_H

#include <zephyr/kernel.h>          /* for kernel functions*/
#include <zephyr/sys/printk.h>      /* for printk()*/
#include <zephyr/timing/timing.h>   /* Kernel timing services */

typedef struct task {
	k_tid_t id;
	int period_ticks;
	int wcet_ms;
} task;

typedef struct task_set {
	task *data;
	int cur_tasks, max_tasks;
} task_set;

typedef struct STBS_table {
	int macrocycle_size, cur_microcycle;
	k_tid_t* tids;
	int** data;
} STBS_table;

/* Static Cyclic Scheduling */
void STBS_Init(int tick_ms, int max_tasks);
int STBS_Start();
void STBS_Stop();
int STBS_Add_Task(int ticks, int wcet_ms, k_tid_t tid);
void STBS_Remove_Task(k_tid_t tid);
void STBS_Wait_Period(k_tid_t tid);

void STBS_Scheduler(void *argA, void *argB, void *argC);
#endif /* STBS_H */