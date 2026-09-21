#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include <string.h>

#include "main.h"
#include "stbs.h"

K_THREAD_STACK_DEFINE(stack1, STACK_SIZE);
K_THREAD_STACK_DEFINE(stack2, STACK_SIZE);
K_THREAD_STACK_DEFINE(stack3, STACK_SIZE);
struct k_thread data1, data2, data3;
k_tid_t tid1, tid2, tid3;
K_SEM_DEFINE(sem_count, 1, 1);

static rtdb db;
static uint8_t rx_buf[2][20], tx_buf[20], fifo[256];
uint8_t *next_rx_buf = rx_buf[1];
static int msg_count = 0, fifo_data = 0, fifo_head = 0, fifo_tail = 0;
int recording_frame = 0, active_rx_buf = 1;

int enqueue(uint8_t val)
{
	if(fifo_data < 256)
	{
		fifo[fifo_head] = val;
		fifo_head = (fifo_head + 1) % 256;
		fifo_data++;
		return(0);
	}
	else
	{
		return(1);
	}
}

uint8_t dequeue()
{
	uint8_t val;
	if(fifo_data > 0)
	{
		val = fifo[fifo_tail];
		fifo_tail = (fifo_tail + 1) % 256;
		fifo_data--;
		return(val);
	}
	return(0); // be careful if data can have zeros, not the case here
}

/* Zephyr */
const struct device *uart = DEVICE_DT_GET(DT_NODELABEL(uart0));

static const struct gpio_dt_spec led1 = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);
static const struct gpio_dt_spec led2 = GPIO_DT_SPEC_GET(DT_ALIAS(led1), gpios);
static const struct gpio_dt_spec led3 = GPIO_DT_SPEC_GET(DT_ALIAS(led2), gpios);
static const struct gpio_dt_spec led4 = GPIO_DT_SPEC_GET(DT_ALIAS(led3), gpios);

static const struct gpio_dt_spec but1 = GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios);
static const struct gpio_dt_spec but2 = GPIO_DT_SPEC_GET(DT_ALIAS(sw1), gpios);
static const struct gpio_dt_spec but3 = GPIO_DT_SPEC_GET(DT_ALIAS(sw2), gpios);
static const struct gpio_dt_spec but4 = GPIO_DT_SPEC_GET(DT_ALIAS(sw3), gpios);

static void uart_cb(const struct device *dev, struct uart_event *event, void *user_data)
{
	switch(event -> type)
	{
		case UART_RX_RDY:
			k_sem_take(&sem_count, K_FOREVER);
			for(int i = event->data.rx.offset; i < event->data.rx.offset + event->data.rx.len; i++)
			{
				if(active_rx_buf)
				{
					if(rx_buf[1][i] == '!')
					{
						recording_frame = 1;
					}
					if(recording_frame)
					{
						enqueue(rx_buf[1][i]);
						if(rx_buf[1][i] == '#')
						{
							recording_frame = 0;
							msg_count++;
						}
					}
				}
				else
				{
					if(rx_buf[0][i] == '!')
					{
						recording_frame = 1;
					}
					if(recording_frame)
					{
						enqueue(rx_buf[0][i]);
						if(rx_buf[0][i] == '#')
						{
							recording_frame = 0;
							msg_count++;
						}
					}
				}
			}
			k_sem_give(&sem_count);
			break;
		case UART_RX_BUF_REQUEST:
			uart_rx_buf_rsp(dev, next_rx_buf, 20);
			active_rx_buf = !active_rx_buf;
			break;
		case UART_RX_BUF_RELEASED:
			next_rx_buf = event->data.rx_buf.buf;
			break;
		default:
			break;
	}
}

// Task 1
void Input_Update(void *arg1, void *arg2, void *arg3)
{
	do
	{
		k_thread_suspend(tid1);
		db.but1 = gpio_pin_get_dt(&but1) ? 1 : 0;
		db.but2 = gpio_pin_get_dt(&but2) ? 1 : 0;
		db.but3 = gpio_pin_get_dt(&but3) ? 1 : 0;
		db.but4 = gpio_pin_get_dt(&but4) ? 1 : 0;
	}
	while(1);
}

// Task 2
void Output_Update(void *arg1, void *arg2, void *arg3)
{
	do
	{	
		k_thread_suspend(tid2);
		gpio_pin_set_dt(&led1, db.led1);
		gpio_pin_set_dt(&led2, db.led2);
		gpio_pin_set_dt(&led3, db.led3);
		gpio_pin_set_dt(&led4, db.led4);
	}
	while(1);
}

// Task 3
void Command_Processor(void *arg1, void *arg2, void *arg3)
{
	uint8_t car, cmd_buf[11];
	int i;
	do
	{
		k_thread_suspend(tid3);
		while(msg_count)
		{
			memset(cmd_buf, 0, 11);
			i = 0;
			car = 0;
			k_sem_take(&sem_count, K_FOREVER);
			while(fifo_data && i < 11 && car != '#')
			{
				car = dequeue();
				cmd_buf[i] = car;
				i++;
			}
			msg_count--;
			k_sem_give(&sem_count);
			if(cmd_buf[0] != '!' || cmd_buf[1] != 'P')
			{
				UART_Send_FrameStructureError(cmd_buf[2]);
			}
			else
			{
				if(cmd_buf[2] == 'A')
				{
					if(cmd_buf[10] != '#')
					{
						UART_Send_FrameStructureError(cmd_buf[2]);
					}
					else
					{
						if(!checksum(cmd_buf, 11))
						{
							UART_Send_ChecksumError(cmd_buf[2]);
						}
						else
						{
							if((cmd_buf[3] != '0' && cmd_buf[3] != '1') 
							|| (cmd_buf[4] != '0' && cmd_buf[4] != '1')
							|| (cmd_buf[5] != '0' && cmd_buf[5] != '1')
							|| (cmd_buf[6] != '0' && cmd_buf[6] != '1'))
							{
								UART_Send_FrameStructureError(cmd_buf[2]);
							}
							else
							{
								UART_Send_CommandOK(cmd_buf[2]);
								if(cmd_buf[3] == '1')
								{
									db.led1 = 1;
								}
								else if(cmd_buf[3] == '0')
								{
									db.led1 = 0;
								}
								if(cmd_buf[4] == '1')
								{
									db.led2 = 1;
								}
								else if(cmd_buf[4] == '0')
								{
									db.led2 = 0;
								}
								if(cmd_buf[5] == '1')
								{
									db.led3 = 1;
								}
								else if(cmd_buf[5] == '0')
								{
									db.led3 = 0;
								}
								if(cmd_buf[6] == '1')
								{
									db.led4 = 1;
								}
								else if(cmd_buf[6] == '0')
								{
									db.led4 = 0;
								}
							}
						}
					}
				}
				else if(cmd_buf[2] == 'E')
				{
					if(cmd_buf[6] != '#')
					{
						UART_Send_FrameStructureError(cmd_buf[2]);
					}
					else
					{
						if(!checksum(cmd_buf, 7))
						{
							UART_Send_ChecksumError(cmd_buf[2]);
						}
						else
						{
							UART_Send_CommandOK(cmd_buf[2]);
							UART_Send_LEDStates();
						}
					}
				}
				else if(cmd_buf[2] == 'I')
				{
					if(cmd_buf[6] != '#')
					{
						UART_Send_FrameStructureError(cmd_buf[2]);
					}
					else
					{
						if(!checksum(cmd_buf, 7))
						{
							UART_Send_ChecksumError(cmd_buf[2]);
						}
						else
						{
							UART_Send_CommandOK(cmd_buf[2]);
							UART_Send_ButtonStates();
						}
					}
				}
				else if(cmd_buf[2] == 'O')
				{
					if(cmd_buf[8] != '#')
					{
						UART_Send_FrameStructureError(cmd_buf[2]);
					}
					else
					{
						if(!checksum(cmd_buf, 9))
						{
							UART_Send_ChecksumError(cmd_buf[2]);
						}
						else
						{
							if(cmd_buf[3] < '1' || cmd_buf[3] > '4' || (cmd_buf[4] != '0' && cmd_buf[4] != '1'))
							{
								UART_Send_FrameStructureError(cmd_buf[2]);
							}
							else
							{
								UART_Send_CommandOK(cmd_buf[2]);
								if(cmd_buf[3] == '1' && cmd_buf[4] == '1')
								{
									db.led1 = 1;
								}
								else if(cmd_buf[3] == '1' && cmd_buf[4] == '0')
								{
									db.led1 = 0;
								}
								else if(cmd_buf[3] == '2' && cmd_buf[4] == '1')
								{
									db.led2 = 1;
								}
								else if(cmd_buf[3] == '2' && cmd_buf[4] == '0')
								{
									db.led2 = 0;
								}
								else if(cmd_buf[3] == '3' && cmd_buf[4] == '1')
								{
									db.led3 = 1;
								}
								else if(cmd_buf[3] == '3' && cmd_buf[4] == '0')
								{
									db.led3 = 0;
								}
								else if(cmd_buf[3] == '4' && cmd_buf[4] == '1')
								{
									db.led4 = 1;
								}
								else if(cmd_buf[3] == '4' && cmd_buf[4] == '0')
								{
									db.led4 = 0;
								}
							}
						}
					}
				}
				else
				{
					UART_Send_UnknownCommand(cmd_buf[2]);
				}
			}
		}
	}
	while(1);
}

int checksum(uint8_t *buf, int buf_len)
{
	int sum = 0;
	for(int i = 1; i < buf_len - 4; i++)
	{
		sum += (int) buf[i];
	}
	return(buf[buf_len - 4] == '0' + ((sum % 1000) / 100)
		 && buf[buf_len - 3] == '0' + ((sum % 100) / 10)
		 && buf[buf_len - 2] == '0' + ((sum % 10)));
}

void UART_Send_CommandOK(uint8_t commandID)
{
	int sum = 'M' + 'Z' + commandID + '1'; 
	tx_buf[0] = '!';
	tx_buf[1] = 'M';
	tx_buf[2] = 'Z';
	tx_buf[3] = commandID;
	tx_buf[4] = '1';
	tx_buf[5] = '0' + (sum % 1000) / 100;
	tx_buf[6] = '0' + (sum % 100) / 10;
	tx_buf[7] = '0' + (sum % 10);
	tx_buf[8] = '#';
	if(commandID == 'A' || commandID == 'O')
	{
		uart_tx(uart, tx_buf, 9, SYS_FOREVER_MS);
	}
}

void UART_Send_UnknownCommand(uint8_t commandID)
{
	int sum = 'M' + 'Z' + commandID + '2'; 
	tx_buf[0] = '!';
	tx_buf[1] = 'M';
	tx_buf[2] = 'Z';
	tx_buf[3] = commandID;
	tx_buf[4] = '2';
	tx_buf[5] = '0' + (sum % 1000) / 100;
	tx_buf[6] = '0' + (sum % 100) / 10;
	tx_buf[7] = '0' + (sum % 10);
	tx_buf[8] = '#';
	uart_tx(uart, tx_buf, 9, SYS_FOREVER_MS);
}

void UART_Send_ChecksumError(uint8_t commandID)
{
	int sum = 'M' + 'Z' + commandID + '3'; 
	tx_buf[0] = '!';
	tx_buf[1] = 'M';
	tx_buf[2] = 'Z';
	tx_buf[3] = commandID;
	tx_buf[4] = '3';
	tx_buf[5] = '0' + (sum % 1000) / 100;
	tx_buf[6] = '0' + (sum % 100) / 10;
	tx_buf[7] = '0' + (sum % 10);
	tx_buf[8] = '#';
	uart_tx(uart, tx_buf, 9, SYS_FOREVER_MS);
}

void UART_Send_FrameStructureError(uint8_t commandID)
{
	int sum = 'M' + 'Z' + commandID + '4'; 
	tx_buf[0] = '!';
	tx_buf[1] = 'M';
	tx_buf[2] = 'Z';
	tx_buf[3] = commandID;
	tx_buf[4] = '4';
	tx_buf[5] = '0' + (sum % 1000) / 100;
	tx_buf[6] = '0' + (sum % 100) / 10;
	tx_buf[7] = '0' + (sum % 10);
	tx_buf[8] = '#';
	uart_tx(uart, tx_buf, 9, SYS_FOREVER_MS);
}

void UART_Send_LEDStates()
{
	int sum;
	tx_buf[9] = '!';
	tx_buf[10] = 'M';
	tx_buf[11] = 'e';
	tx_buf[12] = db.led1 ? '1' : '0';
	tx_buf[13] = db.led2 ? '1' : '0';
	tx_buf[14] = db.led3 ? '1' : '0';
	tx_buf[15] = db.led4 ? '1' : '0';
	sum = 'M' + 'e' + tx_buf[12] + tx_buf[13] + tx_buf[14] + tx_buf[15];
	tx_buf[16] = '0' + (sum % 1000) / 100;
	tx_buf[17] = '0' + (sum % 100) / 10;
	tx_buf[18] = '0' + (sum % 10);
	tx_buf[19] = '#';
	uart_tx(uart, tx_buf, 20, SYS_FOREVER_MS);
}

void UART_Send_ButtonStates()
{
	int sum;
	tx_buf[9] = '!';
	tx_buf[10] = 'M';
	tx_buf[11] = 'i';
	tx_buf[12] = db.but1 ? '1' : '0';
	tx_buf[13] = db.but2 ? '1' : '0';
	tx_buf[14] = db.but3 ? '1' : '0';
	tx_buf[15] = db.but4 ? '1' : '0';
	sum = 'M' + 'i' + tx_buf[12] + tx_buf[13] + tx_buf[14] + tx_buf[15];
	tx_buf[16] = '0' + (sum % 1000) / 100;
	tx_buf[17] = '0' + (sum % 100) / 10;
	tx_buf[18] = '0' + (sum % 10);
	tx_buf[19] = '#';
	uart_tx(uart, tx_buf, 20, SYS_FOREVER_MS);
}

int main(void)
{
	int ret;
	if (!device_is_ready(uart)) {
		printk("UART device not ready\n");
		return 1;
	}
	ret = uart_callback_set(uart, uart_cb, NULL);
	if (ret) {
		return 1;
	}
	ret = uart_rx_enable(uart, rx_buf[0], 20, RECEIVE_TIMEOUT);
	if (ret) {
		return 1;
	}
	ret = gpio_pin_configure_dt(&led1, GPIO_OUTPUT_ACTIVE);
	if (ret < 0) {
		return 1;
	}
	ret = gpio_pin_configure_dt(&led2, GPIO_OUTPUT_ACTIVE);
	if (ret < 0) {
		return 1;
	}
	ret = gpio_pin_configure_dt(&led3, GPIO_OUTPUT_ACTIVE);
	if (ret < 0) {
		return 1;
	}
	ret = gpio_pin_configure_dt(&led4, GPIO_OUTPUT_ACTIVE);
	if (ret < 0) {
		return 1;
	}
	ret = gpio_pin_configure_dt(&but1, GPIO_INPUT);
	if (ret < 0) {
		return -1;
	}
	ret = gpio_pin_configure_dt(&but2, GPIO_INPUT);
	if (ret < 0) {
		return -1;
	}
	ret = gpio_pin_configure_dt(&but3, GPIO_INPUT);
	if (ret < 0) {
		return -1;
	}
	ret = gpio_pin_configure_dt(&but4, GPIO_INPUT);
	if (ret < 0) {
		return -1;
	}

	db.led1 = 0;
	db.led2 = 0;
	db.led3 = 1;
	db.led4 = 1;

	tid1 = k_thread_create(&data1, stack1, K_THREAD_STACK_SIZEOF(stack1), Input_Update, NULL, NULL, NULL, TASK_PRIORITY, 0, K_NO_WAIT);
	tid2 = k_thread_create(&data2, stack2, K_THREAD_STACK_SIZEOF(stack2), Output_Update, NULL, NULL, NULL, TASK_PRIORITY, 0, K_NO_WAIT);
	tid3 = k_thread_create(&data3, stack3, K_THREAD_STACK_SIZEOF(stack3), Command_Processor, NULL, NULL, NULL, TASK_PRIORITY, 0, K_NO_WAIT);
	
	STBS_Init(50, 3);
	STBS_Add_Task(1, 5, tid1);
	STBS_Add_Task(1, 5, tid2);
	STBS_Add_Task(2, 20, tid3);
	STBS_Start();
}