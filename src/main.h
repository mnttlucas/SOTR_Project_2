#ifndef MAIN_H
#define MAIN_H

// UART
#define SLEEP_TIME_MS 100
#define RECEIVE_TIMEOUT 100

// Tasks
#define STACK_SIZE 1024
#define TASK_PRIORITY 1

// RTDB
typedef struct rtdb {
	int led1, led2, led3, led4;
	int but1, but2, but3, but4;
} rtdb;

// FIFO
int enqueue(uint8_t val);
uint8_t dequeue();

// Tasks
void Input_Update(void *arg1, void *arg2, void *arg3);
void Output_Update(void *arg1, void *arg2, void *arg3);
void Command_Processor(void *arg1, void *arg2, void *arg3);

// UART
void UART_Send_CommandOK(uint8_t commandID);
void UART_Send_UnknownCommand(uint8_t commandID);
void UART_Send_ChecksumError(uint8_t commandID);
void UART_Send_FrameStructureError(uint8_t commandID);
void UART_Send_LEDStates();
void UART_Send_ButtonStates();

// Command Processor
int checksum(uint8_t *buf, int buf_len);

#endif /* MAIN_H */