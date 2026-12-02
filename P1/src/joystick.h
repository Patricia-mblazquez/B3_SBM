#ifndef JOYSTICK_H
#define JOYSTICK_H

/*----------------- INCLUDES NECESARIOS -----------------*/
#include "stm32f4xx_hal.h"
#include "cmsis_os2.h"
#include <stdbool.h>
#include <stdint.h>

/*----------------- DEFINICIONES Y CONSTANTES -----------------*/
#define JOY_PORT_ARRIBA     GPIOB
#define JOY_PIN_ARRIBA      GPIO_PIN_10
#define JOY_PORT_DERECHA    GPIOB
#define JOY_PIN_DERECHA     GPIO_PIN_11
#define JOY_PORT_ABAJO      GPIOE
#define JOY_PIN_ABAJO       GPIO_PIN_12
#define JOY_PORT_IZQ        GPIOE
#define JOY_PIN_IZQ         GPIO_PIN_14
#define JOY_PORT_CENTRO     GPIOE
#define JOY_PIN_CENTRO      GPIO_PIN_15

#define JOY_GESTO_ARRIBA    1
#define JOY_GESTO_DERECHA   2
#define JOY_GESTO_ABAJO     3
#define JOY_GESTO_IZQ       4
#define JOY_GESTO_CENTRO    5

#define UMBRAL_LARGA        1000U  // 1 segundo (en ms)
#define TIEMPO_REBOTE       50U    // 50 ms antirrebote
#define JOY_FLAG_EXTI       0x01U

/*----------------- TIPOS DE DATOS (STRUCTS) -----------------*/
typedef struct {
    uint8_t gesto;
    bool    es_larga;
} mensaje_joystick;

/*----------------- VARIABLES GLOBALES -----------------*/
extern osMessageQueueId_t cola_joystick;

/*----------------- FUNCIONES PÚBLICAS -----------------*/
int Joystick_Init(void);
int Init_Thjoy_Test(void); //Test para probar el funcionamiento

#endif 