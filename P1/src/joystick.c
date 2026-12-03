/***********************************************************
* Módulo: JOYSTICK
* Módulo encargado de detectar e identificar una 
* pulsación (corta o larga) en el joystick
* 
* Autor: Patricia Martín y Ainhoa Álvarez
* Fecha: Diciembre 2026
***********************************************************/

#include "joystick.h"

/*==========================================================
=                  DECLARACIÓN DE FUNCIONES                 =
==========================================================*/

int Joystick_Init(void);

static void Init_joy(void);                   //static (uso interno)
static uint8_t Joystick_Read(void);           //static (uso interno)
void EXTI15_10_IRQHandler(void);
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin); // Callback HAL obligatorio para despertar el hilo

static int Init_MsgQueue_joystick(void);     
static int Init_Thjoy(void);                 
static void Thjoy(void *argument);      

static void Timerjoy_Callback(void const *arg);
static int Init_Timerjoy(void);

static void Timerlargo_Callback(void const *arg);
static int Init_Timerlargo(void);

// Hilo opcional de prueba para depurar el módulo aislado
int Init_Thjoy_Test(void);
static void Thjoy_Test(void *argument);


/*==========================================================
=                VARIABLES Y OBJETOS GLOBALES               =
==========================================================*/

static bool joystick_inicializado = false;
static bool esperando_soltar_rebote = false;  //Controla el antirrebote de 50 ms al soltar el botón
static uint8_t gesto_actual = 0;
static uint32_t tiempo_pulsado_ms = 0;        

// Variables Thread
static osThreadId_t tid_Thjoy;                
static osThreadId_t tid_Thjoy_Test;           

// Variables Timer
static osTimerId_t timerjoy;                  
static osTimerId_t timerlargo;                

osMessageQueueId_t cola_joystick;

/*==========================================================
=                  INICIALIZACIÓN MÓDULO                    =
==========================================================*/

int Joystick_Init(void){
	
	Init_joy();
	
	if (Init_MsgQueue_joystick() != 0) return -1;
	if (Init_Thjoy() != 0) return -1;
	
	Init_Timerjoy();
	Init_Timerlargo();
	
	return 0;
}

static void Init_joy(void){
	GPIO_InitTypeDef GPIO_InitStruct = {0};   
	
	if (!joystick_inicializado){
		__HAL_RCC_GPIOB_CLK_ENABLE();
		__HAL_RCC_GPIOE_CLK_ENABLE();
		
		GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
		GPIO_InitStruct.Pull = GPIO_PULLDOWN;	
		
		// [MODIFICADO] Agrupados los pines de GPIOB (PB10 Arriba, PB11 Derecha) en una sola llamada
		GPIO_InitStruct.Pin = JOY_PIN_ARRIBA | JOY_PIN_DERECHA;
		HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);
		
		// [MODIFICADO] Agrupados los pines de GPIOE (PE12 Abajo, PE14 Izq, PE15 Centro) en una sola llamada
		GPIO_InitStruct.Pin = JOY_PIN_ABAJO | JOY_PIN_IZQ | JOY_PIN_CENTRO;
		HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);
		
		//Reactivar_EXTI_Limpio();                  // [NUEVO] Limpia flags previos antes de habilitar NVIC
		HAL_NVIC_SetPriority(EXTI15_10_IRQn, 5, 0);
		HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
		
		joystick_inicializado = true;
	}
}

static uint8_t Joystick_Read(void){
	if(HAL_GPIO_ReadPin(JOY_PORT_ARRIBA, JOY_PIN_ARRIBA)   == GPIO_PIN_SET) return JOY_GESTO_ARRIBA;
	if(HAL_GPIO_ReadPin(JOY_PORT_DERECHA, JOY_PIN_DERECHA) == GPIO_PIN_SET) return JOY_GESTO_DERECHA;
	if(HAL_GPIO_ReadPin(JOY_PORT_ABAJO, JOY_PIN_ABAJO)     == GPIO_PIN_SET) return JOY_GESTO_ABAJO;
	if(HAL_GPIO_ReadPin(JOY_PORT_IZQ, JOY_PIN_IZQ)         == GPIO_PIN_SET) return JOY_GESTO_IZQ;
	if(HAL_GPIO_ReadPin(JOY_PORT_CENTRO, JOY_PIN_CENTRO)   == GPIO_PIN_SET) return JOY_GESTO_CENTRO;
	
	return 0;
}


/*==========================================================
=              INTERRUPCIONES EXTERNAS (EXTI)               =
==========================================================*/

void EXTI15_10_IRQHandler(void){
	HAL_GPIO_EXTI_IRQHandler(JOY_PIN_ARRIBA);
	HAL_GPIO_EXTI_IRQHandler(JOY_PIN_DERECHA);
	HAL_GPIO_EXTI_IRQHandler(JOY_PIN_ABAJO);
	HAL_GPIO_EXTI_IRQHandler(JOY_PIN_IZQ);
	HAL_GPIO_EXTI_IRQHandler(JOY_PIN_CENTRO);
}

// EXTI15_10_IRQHandler avisa al hilo Thjoy
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin){
	if ((tid_Thjoy != NULL) &&
	    (GPIO_Pin == JOY_PIN_ARRIBA || GPIO_Pin == JOY_PIN_DERECHA ||
	     GPIO_Pin == JOY_PIN_ABAJO  || GPIO_Pin == JOY_PIN_IZQ     ||
	     GPIO_Pin == JOY_PIN_CENTRO)) {
		
		HAL_NVIC_DisableIRQ(EXTI15_10_IRQn); // Desactiva EXTI mientras dura el rebote
		osThreadFlagsSet(tid_Thjoy, JOY_FLAG_EXTI);
	}
}


/*==========================================================
=                    THREAD DEL JOYSTICK                    =
==========================================================*/

static int Init_MsgQueue_joystick (void) {
	cola_joystick = osMessageQueueNew(10, sizeof(mensaje_joystick), NULL);
	if (cola_joystick == NULL) {
		return (-1);
	}
	return(0);
}

static int Init_Thjoy (void) {
	tid_Thjoy = osThreadNew(Thjoy, NULL, NULL);
	if (tid_Thjoy == NULL) {
		return(-1);
	}
	return(0);
}
 
static void Thjoy (void *argument) {
	(void)argument;
	
	while (1) {
		osThreadFlagsWait(JOY_FLAG_EXTI, osFlagsWaitAny, osWaitForever);
		esperando_soltar_rebote = false;          // Pulsación nueva
		osTimerStop(timerjoy);
		osTimerStart(timerjoy, TIEMPO_REBOTE);    
	}
}


/*==========================================================
=                    TIMER DEL JOYSTICK                    =
==========================================================*/

// --- Timer para eliminar el ruido (al pulsar y al soltar) --- //
static void Timerjoy_Callback (void const *arg) {
	(void)arg;
	
	// [NUEVO] Si venimos de soltar el joystick, ya pasaron 50 ms de calma: rearmamos EXTI
	if (esperando_soltar_rebote) {
		esperando_soltar_rebote = false;
		HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
		return;
	}
	else{
		HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
	}
	
	
	uint8_t gesto = Joystick_Read();
	
	if(gesto != 0){
		gesto_actual = gesto;
		tiempo_pulsado_ms = TIEMPO_REBOTE;        // Lleva 50 ms pulsado
		osTimerStop(timerlargo);
		osTimerStart(timerlargo, TIEMPO_REBOTE);  //Arranca muestreo cada 50 ms
	}
}
 
static int Init_Timerjoy (void) {
	timerjoy = osTimerNew((osTimerFunc_t)&Timerjoy_Callback, osTimerOnce, NULL, NULL);
	return 0;
}

// --- Timer para distinguir pulsación CORTA (<1000 ms) vs LARGA (>=1000 ms) --- //
static void Timerlargo_Callback (void const *arg) {
	(void)arg;
	
	mensaje_joystick msg;
	uint8_t gesto = Joystick_Read();            //Comprueba si el usuario sigue manteniendo el botón
	
	if (gesto == gesto_actual) {
		//Sigue pulsado: sumamos 50 ms y comprobamos si llega a 1000 ms
		tiempo_pulsado_ms += TIEMPO_REBOTE;
		
		if (tiempo_pulsado_ms >= UMBRAL_LARGA) {
			osTimerStop(timerlargo);
			msg.gesto = gesto_actual;
			msg.es_larga = true;                    //Rellena el campo es_larga a TRUE (pulsación larga)
			osMessageQueuePut(cola_joystick, &msg, 0, 0);
			
			gesto_actual = 0;
			esperando_soltar_rebote = true;         //Espera 50 ms de antirrebote al soltar
			osTimerStart(timerjoy, TIEMPO_REBOTE);
		}
	} else {
		// Se soltó antes de llegar a 1000 ms -> es pulsación CORTA
		osTimerStop(timerlargo);
		msg.gesto = gesto_actual;
		msg.es_larga = false;
		osMessageQueuePut(cola_joystick, &msg, 0, 0);
		
		gesto_actual = 0;
		esperando_soltar_rebote = true;           
		osTimerStart(timerjoy, TIEMPO_REBOTE);
	}
}

static int Init_Timerlargo (void) {
	//osTimerPeriodic para medir cada 50 ms si sigue pulsado
	timerlargo = osTimerNew((osTimerFunc_t)&Timerlargo_Callback, osTimerPeriodic, NULL, NULL);
	return 0;
}


/*==========================================================
=               HILO DE TEST (OPCIONAL)                     =
==========================================================*/

volatile mensaje_joystick debug_joy_rx;

int Init_Thjoy_Test(void) {
	tid_Thjoy_Test = osThreadNew(Thjoy_Test, NULL, NULL);
	return (tid_Thjoy_Test != NULL) ? 0 : -1;
}

static void Thjoy_Test(void *argument) {
	(void)argument;
	mensaje_joystick rx;
	
	while (1) {
		if (osMessageQueueGet(cola_joystick, &rx, NULL, osWaitForever) == osOK) {
			debug_joy_rx = rx;
		}
	}
}