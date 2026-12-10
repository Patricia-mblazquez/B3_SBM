
#ifndef RGB_H
#define RGB_H

/*----------------- INCLUDES NECESARIOS -----------------*/

#include "cmsis_os2.h"                         
#include "stm32f4xx_hal.h"


/*----------------- TIPOS DE DATOS (STRUCTS) -----------------*/
typedef struct {                               
  uint8_t R;
	uint8_t G;
	uint8_t B;
} mensaje_RGB;

/*----------------- VARIABLES GLOBALES -----------------*/

// Thread
extern osThreadId_t tid_ThRGB;
extern osThreadId_t tid_ThRGB_Prueba;

// Cola de mensajes entre hilos
extern osMessageQueueId_t q_RGB;

/******** DECLARACIÓN DE FUNCIONES ********/
 
int Init_ThRGB (void);


#endif
