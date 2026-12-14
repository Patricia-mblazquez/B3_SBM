#ifndef MOD_LCD_H
#define MOD_LCD_H

#include "stm32f4xx_hal.h"
#include "cmsis_os2.h"

/******** ESTRUCTURAS DE DATOS DEL LCD ********/

typedef struct{
	uint8_t Buf[40];
	uint8_t linea;
	uint8_t subrayado; // 0: nada, 1: horas, 2: minutos, 3: segundos
}MSGQUEUE_LCD_t;

extern osMessageQueueId_t q_lcd;


/******** DECLARACIÓN DE FUNCIONES ********/
int Init_Th_LCD (void);


#endif
