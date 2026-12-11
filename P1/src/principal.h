/***********************************************************
* Módulo: PRINCIPAL (Cabecera)
* Definición de estados del autómata, comandos de control
* remoto por COM-PC, estructura del buffer circular y
* prototipos de funciones del hilo controlador.
* 
* Autoras: Patricia Martín y Ainhoa Álvarez
* Fecha: Diciembre 2026
***********************************************************/

#ifndef PRINCIPAL_H
#define PRINCIPAL_H

/*==========================================================
=                   INCLUDES NECESARIOS                     =
==========================================================*/
#include "stm32f4xx_hal.h"
#include "cmsis_os2.h"
#include <stdbool.h>
#include <stdint.h>

#include "clock.h"
#include "joystick.h"
#include "lcd.h"
#include "com.h"
#include "i2c_bus.h"
#include "pwm.h"

/*==========================================================
=                DEFINICIONES Y CONSTANTES                  =
==========================================================*/

/*---- Estados del autómata de la aplicación ----*/
#define MODO_REPOSO     0xF1
#define MODO_MANUAL     0xF2
#define MODO_AUTO       0xF3
#define MODO_PROG_HORA  0xF4

/*---- Identificadores de campos de tiempo ----*/
#define HORAS           0xE1
#define SEGUNDOS        0xE2
#define MINUTOS         0xE3

/*---- Comandos de recepción desde PC (COM-PC) ----*/
#define CMD_PUESTA_HORA   0x20
#define CMD_ESTABLECE_LR  0x25
#define CMD_GET_MEDIDAS   0x55
#define CMD_DEL_MEDIDAS   0x60

/*---- Comandos de respuesta hacia PC (COM-PC) ----*/
#define CMD_RESPUESTA_PUESTA_HORA   0xDF
#define CMD_RESPUESTA_ESTABLECE_LR  0xDA
#define CMD_RESPUESTA_GET_MEDIDAS   0xAF
#define CMD_RESPUESTA_DEL_MEDIDAS   0x9F


/*==========================================================
=                TIPOS DE DATOS (STRUCTS)                   =
==========================================================*/

/*---- Registro individual del buffer circular de medidas ----*/
typedef struct {
  char BufCircular[80];
  int length;
} medida_t;

#endif