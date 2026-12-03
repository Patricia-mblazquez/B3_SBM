/***********************************************************
* Módulo: COM-PC
* Módulo encargado de la comunicación con el PC a través
* de la línea serie integrada en el USB
* 
* Autor: Patricia Martín y y Ainhoa Álvarez
* Fecha: Diciembre 2026
***********************************************************/

#include "com.h"
#include <string.h>

/*==========================================================
=                VARIABLES Y OBJETOS GLOBALES               =
==========================================================*/

osThreadId_t tid_Thcom;                       
osMessageQueueId_t cola_COM;
osThreadId_t tid_Thcom_Prueba;

static UART_HandleTypeDef huart3;

/*==========================================================
=                  DECLARACIÓN DE FUNCIONES                 =
==========================================================*/

// Hilo de COM-PC
int Init_Thcom (void);
void Thcom (void *argument);                  

// Hilo de prueba
int Init_Thcom_Prueba (void);
void Thcom_Prueba (void *argument);

// Inicialización UART
void UART_Init(void);


/*==========================================================
=                    INICIALIZACIÓN UART                   =
==========================================================*/

void UART_Init(void){
	__HAL_RCC_GPIOD_CLK_ENABLE();
	__HAL_RCC_USART3_CLK_ENABLE();
	
	GPIO_InitTypeDef GPIO_InitStruct;
	
	GPIO_InitStruct.Pin = GPIO_PIN_8 | GPIO_PIN_9;
	GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
	GPIO_InitStruct.Alternate = GPIO_AF7_USART3;
	HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);
	
	
	huart3.Instance = USART3;
	huart3.Init.BaudRate = 9600;
	huart3.Init.WordLength = UART_WORDLENGTH_8B;
	huart3.Init.StopBits = UART_STOPBITS_1;
	huart3.Init.Parity = UART_PARITY_NONE;
	huart3.Init.Mode = UART_MODE_TX_RX;
	
	HAL_UART_Init(&huart3);
}


/*==========================================================
=                       THREAD DE COM-PC                      =
==========================================================*/

int Init_Thcom (void) {
 
	cola_COM = osMessageQueueNew(10, sizeof(char[64]), NULL);
	
  tid_Thcom = osThreadNew(Thcom, NULL, NULL);
  if (tid_Thcom == NULL) {
    return(-1);
  }
	
  return(0);
}
 
void Thcom (void *argument) {
	(void)argument;
	
	char mensaje[64];
	
  while (1) {
    osMessageQueueGet(cola_COM, mensaje, NULL, osWaitForever);
		
		HAL_UART_Transmit(&huart3, (uint8_t*)mensaje, strlen(mensaje), HAL_MAX_DELAY);
		
  }
}

/*==========================================================
=                       THREAD DE PRUEBA                      =
==========================================================*/

int Init_Thcom_Prueba (void) {
 
  tid_Thcom_Prueba = osThreadNew(Thcom_Prueba, NULL, NULL);
  if (tid_Thcom_Prueba == NULL) {
    return(-1);
  }
	
  return(0);
}
 
void Thcom_Prueba (void *argument) {
	(void)argument;
 
	char mensaje[]= "Mensaje de prueba\r\n";
	
  while (1) {
    osMessageQueuePut(cola_COM, mensaje, 0, 0);
		osDelay(1000);
  }
}

