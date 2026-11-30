
#ifndef CLOCK_H
#define CLOCK_H

#include "cmsis_os2.h"

/*----------------- Declaraciones globales -----------------*/

extern osThreadId_t tid_Thclock;                        // thread id

extern volatile uint32_t segundos;
extern volatile uint32_t minutos;
extern volatile uint32_t horas;

/*----------------- Funciones -----------------*/

int Init_Thclock (void);
void Thclock (void *argument);

#endif
