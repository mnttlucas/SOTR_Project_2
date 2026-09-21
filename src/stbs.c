#include <stdlib.h> // for qsort -  https://www.tutorialspoint.com/c_standard_library/c_function_qsort.htm 
#include "stbs.h"

#define STACK_SIZE 1024
#define STBS_scheduler_prio 1

K_THREAD_STACK_DEFINE(STBS_scheduler_stack, STACK_SIZE);
K_TIMER_DEFINE(STBS_scheduler_timer, NULL, NULL);

int STBS_tick_ms;
int STBS_running = 0;
k_tid_t STBS_scheduler_tid;

struct k_thread STBS_scheduler_data;
struct task_set task_list;
struct STBS_table task_table;

void STBS_Init(int tick_ms, int max_tasks)
{
	STBS_tick_ms = tick_ms;
	task_list.max_tasks = max_tasks;
	task_list.cur_tasks = 0;
	task_list.data = malloc(sizeof(task) * max_tasks);
}

// Function to compute the Greatest Common Divisor (GCD) using the Euclidean algorithm
int gcd(int a, int b) {
    while (b != 0) {
        int temp = b;
        b = a % b;
        a = temp;
    }
    return a;
}

// Function to compute the Least Common Multiple (LCM)
int lcm(int a, int b) {
    return (a / gcd(a, b)) * b;
}

int task_set_lcm() {
    int result = task_list.data[0].period_ticks;
    for (int i = 1; i <task_list.cur_tasks; i++) {
        result = lcm(result, task_list.data[i].period_ticks);
    }
    return result;
}

int compare_periods(const void *a, const void *b){
	return (*(task *)a).period_ticks - (*(task *)b).period_ticks;
}

int STBS_Start(){
	if (task_list.data == NULL || task_list.cur_tasks == 0) {
        return 1; 
    }

	// Find the table size (minimun common multiple of task periods)
	int table_rows = task_set_lcm();

	if(table_rows > 60){
		printk("Macrocycle size too big for STBS Scheduler: %d", table_rows);
		return 1;
	}

	// Sort task set by period
	qsort(task_list.data, task_list.cur_tasks, sizeof(task), compare_periods);

	// Allocate space for the table
	task_table.data = malloc(sizeof(int*) * table_rows);
	for(int i = 0; i < table_rows; i++){
		task_table.data[i] = malloc(sizeof(int) * (task_list.cur_tasks + 1));
		task_table.data[i][0] = 0;
	}
	task_table.cur_microcycle = 0;
	task_table.macrocycle_size = table_rows;

	task_table.tids = malloc(sizeof(k_tid_t) * task_list.cur_tasks);
	for(int i = 0; i < task_list.cur_tasks; i++){
		task_table.tids[i] = task_list.data[i].id;
	}

	// Go tick by tick and create the table
	int* queue = malloc(sizeof(int) * task_list.cur_tasks);
	for(int i = 0; i < task_list.cur_tasks; i++){
		queue[i] = 0;
	}

	for(int tick = 0; tick < table_rows; tick++){
		int time_used_ms = 0;
		for(int task_idx = 0; task_idx < task_list.cur_tasks; task_idx++){
			if(queue[task_idx] <= 0){
				// Task wants to activate
				if(time_used_ms + task_list.data[task_idx].wcet_ms < STBS_tick_ms){
					// Task has time to execute
					time_used_ms += task_list.data[task_idx].wcet_ms;
					task_table.data[tick][0]++;
					task_table.data[tick][task_table.data[tick][0]] = task_idx;
					queue[task_idx] += task_list.data[task_idx].period_ticks;
				}
			}
			queue[task_idx]--;
			if(queue[task_idx] <= -task_list.data[task_idx].period_ticks){
				printk("Unable to schedule the requested task set. Error at tick %d, task %d\n", tick, task_idx);
				return 1;
			}
		}
	}

	// Print the table
	/*
	printk("table:\n");
	for(int i = 0; i < table_rows; i++)
	{
		for(int j = 0; j < task_list.cur_tasks + 1; j++)
		{
			printk("%d ", task_table.data[i][j]);
		}
		printk("\n");
	}
	*/

	// Create the scheduler task
	k_thread_create(&STBS_scheduler_data, STBS_scheduler_stack, 
						K_THREAD_STACK_SIZEOF(STBS_scheduler_stack),
						STBS_Scheduler, NULL, NULL, NULL, 2, 0, K_NO_WAIT);
	STBS_running = 1;
	return(0);
}

void STBS_Stop(){
	STBS_running = 0;
}

int STBS_Add_Task(int period_ticks, int wcet_ms, k_tid_t tid){
	if(task_list.cur_tasks == task_list.max_tasks){
		printk("Error! Max Number of tasks exceeded.");
		return 1;
	}
	task_list.data[task_list.cur_tasks].period_ticks = period_ticks;
	task_list.data[task_list.cur_tasks].wcet_ms = wcet_ms;
	task_list.data[task_list.cur_tasks].id = tid;
	task_list.cur_tasks += 1;
	return 0;
}

void STBS_Remove_Task(k_tid_t tid){
	for(int i = 0; i < task_list.cur_tasks; i++){
		if(task_list.data[i].id == tid){
			for(int j = i; j < task_list.cur_tasks-1; j++){
				task_list.data[j].period_ticks = task_list.data[j+1].period_ticks;
				task_list.data[j].id = task_list.data[j+1].id;
			}
			break;
		}
	}
	task_list.cur_tasks -= 1;
}

void STBS_Wait_Period(k_tid_t tid){
	k_thread_suspend(tid);
}

void STBS_Scheduler(void *argA, void *argB, void *argC){
    /* Start periodic timer that expires once every STBS_scheduler_period ms */
    k_timer_start(&STBS_scheduler_timer, K_MSEC(STBS_tick_ms), K_MSEC(STBS_tick_ms));
	 int activations, tick = 0, i, state, macro_size = task_table.macrocycle_size;

	while(1){
		/* Wait for timer event */
        k_timer_status_sync(&STBS_scheduler_timer);

		if(STBS_running){
			state = tick % macro_size;
			activations = task_table.data[state][0];
			for(i = 1; i <= activations; i++)
			{
				k_thread_resume(task_table.tids[task_table.data[state][i]]);
			}
			tick++;
		}
	}
}