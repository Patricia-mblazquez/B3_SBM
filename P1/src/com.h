#ifndef COM_H
#define COM_H

/*----------------- INCLUDES NECESARIOS -----------------*/

#include "cmsis_os2.h"
#include "stm32f4xx_hal.h"

/*----------------- VARIABLES GLOBALES -----------------*/

// Threads
extern osThreadId_t tid_Thcom;                
extern osThreadId_t tid_Thcom_Prueba;

// Cola de mensajes entre hilos
extern osMessageQueueId_t cola_COM;


/*----------------- FUNCIONES -----------------*/

void UART_Init(void);

// Hilo de COM-PC
int Init_Thcom (void);
void Thcom (void *argument);           

// Hilo de prueba
int Init_Thcom_Prueba (void);
void Thcom_Prueba (void *argument);



#endif
