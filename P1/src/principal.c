/***********************************************************
* Módulo: PRINCIPAL
* Módulo encargado de gestionar el autómata de estados de la
* aplicación y coordinar la comunicación entre todos los
* periféricos mediante colas de mensajes.
* 
* Autoras: Patricia Martín y Ainhoa Álvarez
* Fecha: Diciembre 2026
***********************************************************/

#include "principal.h"
#include <stdio.h>
#include <string.h>

/*==========================================================
=                VARIABLES Y OBJETOS GLOBALES               =
==========================================================*/

/*---- Estado global del autómata ----*/
uint8_t modo;

/*---- Hilo principal y estados de retorno RTOS ----*/
osThreadId_t tid_Thprin;

osStatus_t statusRGB;
osStatus_t status_lum;
osStatus_t status_pot;
osStatus_t status_com_pc;

/*---- Identificadores externos de las colas de los módulos ----*/
extern osMessageQueueId_t mid_Msg_pulsacion;
extern osMessageQueueId_t mid_Msg_LCD;
extern osMessageQueueId_t cola_rgb;
extern osMessageQueueId_t mid_Msg_RX;
extern osMessageQueueId_t mid_Msg_TX;
extern osMessageQueueId_t cola_luminosidad;
extern osMessageQueueId_t cola_pot;
extern osMessageQueueId_t cola_pwm;

/*---- Estructuras de mensajes para los distintos módulos ----*/
MSGQUEUE_OBJ_LCD mensaje_lcd_reposo;
MSGQUEUE_OBJ_LCD mensaje_lcd_manual;
MSGQUEUE_OBJ_LCD mensaje_lcd_auto;
MSGQUEUE_OBJ_LCD mensaje_lcd_programacion;
MSGQUEUE_OBJ_RX  mensaje_com_pc_recibido;
MSGQUEUE_OBJ_TX  mensaje_com_pc_mandado;
MSGQUEUE_OBJ_joystick valor_cola_joystick;
MSGQUEUE_PWM_t pwm_mandado;
uint8_t buffCOM[50];
MENSAJE_RGB leg_rgb;
datos_pot_t datos_pot_recibidos;

/*---- Variables externas y provisionales del reloj ----*/
extern uint8_t horas;
extern uint8_t segundos;
extern uint8_t minutos;

int h_recibida, m_recibida, s_recibida; // Valores de la hora recibidos por COM-PC

int horas_provisional = 0;
int minutos_provisional = 2;
int segundos_provisional = 0;

/*---- Variables para el modo programación ----*/
uint16_t Lref_global = 1500;            // Valor inicial de la luminosidad de referencia
static uint8_t campo_sel = 0;           // 0: Horas, 1: Minutos, 2: Segundos, 3: Lref
static int h_tmp = 0, m_tmp = 0, s_tmp = 0;
static uint16_t lref_tmp = 1500;
static bool editando = false;
int lref_recibida;                      // Luminosidad de referencia recibida mediante COM-PC

/*---- Buffer circular de medidas (máximo 20 registros) ----*/
medida buffer_medidas[20];              // Array con las medidas almacenadas
int indice_medidas = 0;                 // Posición de escritura de la siguiente medida
int num_medidas = 0;                    // Número total de medidas guardadas actualmente

/*---- Variables de medida y control ----*/
float L_med;                            // Luminosidad medida por el sensor
float L_ref_pot;                        // Luminosidad de referencia leída del potenciómetro 1
float pwm_leido;                        // Ciclo PWM leído del potenciómetro 2

/*---- Atributos del hilo principal ----*/
const osThreadAttr_t ThPrincipal_attr = {.stack_size = 1024};


/*==========================================================
=                  CREACIÓN DEL HILO PRINCIPAL              =
==========================================================*/

int Init_Thprin(void) {
  tid_Thprin = osThreadNew(Thprin, NULL, &ThPrincipal_attr);
  
  if (tid_Thprin == NULL) 
  {
    return(-1);
  }
  return(0);
}


/*==========================================================
=              AUTÓMATA DE ESTADOS (THREAD)                 =
==========================================================*/

void Thprin (void *argument) { 
  // Apagar el LED PWM al arrancar
  pwm_mandado.ciclo = 0;
  osMessageQueuePut(cola_pwm, &pwm_mandado, 0, 0);
  
  modo = MODO_REPOSO;
  
  while(1) 
  {
    // Lectura periódica (timeout 50 ms) del joystick y del sensor de luminosidad
    osMessageQueueGet(mid_Msg_pulsacion, &valor_cola_joystick, NULL, 50);
    status_lum = osMessageQueueGet(cola_luminosidad, &L_med, NULL, 50);
    
    /*--- ESTADO 1: MODO REPOSO ---*/
    if(modo == MODO_REPOSO){
          modoReposo();
      
          // Pulsación larga en el joystick -> pasar a MODO MANUAL
          if(valor_cola_joystick.TipoPulsacion == 2){
          valor_cola_joystick.TipoPulsacion = 0;
            
          // Apagar el LED RGB antes de cambiar de estado
          leg_rgb.color = 0;
          statusRGB = osMessageQueuePut(cola_rgb, &leg_rgb, 0, 0);
          modo = MODO_MANUAL;
        } 
          
    /*--- ESTADO 2: MODO MANUAL ---*/
    } else if(modo == MODO_MANUAL){
      
        status_pot = osMessageQueueGet(cola_pot, &datos_pot_recibidos, NULL, 50);
        modoManual();
      
        // Pulsación larga en el joystick -> pasar a MODO AUTOMÁTICO
        if(valor_cola_joystick.TipoPulsacion == 2){
          leg_rgb.color = 0;
          statusRGB = osMessageQueuePut(cola_rgb, &leg_rgb, 0, 0);
          valor_cola_joystick.TipoPulsacion = 0;
          modo = MODO_AUTO;
        }
      
    /*--- ESTADO 3: MODO AUTOMÁTICO ---*/
    } else if(modo == MODO_AUTO){
      
        modoAuto();
      
        // Pulsación larga en el joystick -> apagar PWM y pasar a MODO PROGRAMACIÓN
        if(valor_cola_joystick.TipoPulsacion == 2){
          leg_rgb.color = 0;
          statusRGB = osMessageQueuePut(cola_rgb, &leg_rgb, 0, 0);
          valor_cola_joystick.TipoPulsacion = 0;
          pwm_mandado.ciclo = 0;
          osMessageQueuePut(cola_pwm, &pwm_mandado, 0, 0);
          modo = MODO_PROG_HORA;
        }
 
    /*--- ESTADO 4: MODO PROGRAMACIÓN ---*/
    }else if(modo == MODO_PROG_HORA){
      
        modoProgHora();
        modoProgHora_COM();
      
        // Pulsación larga en el joystick -> cancelar edición y volver a MODO REPOSO
        if(valor_cola_joystick.TipoPulsacion == 2){
          valor_cola_joystick.TipoPulsacion = 0;
          editando = false;
          leg_rgb.color = 0;
          statusRGB = osMessageQueuePut(cola_rgb, &leg_rgb, 0, 0);
          modo = MODO_REPOSO;
          
        }
 
    }
    
    osThreadYield(); 
  }
}


/*==========================================================
=                  GESTIÓN DE LOS MODOS                     =
==========================================================*/

/*----------------------------------------------------------
 * MODO REPOSO:
 * Enciende el LED RGB verde y muestra en el LCD el título
 * de la aplicación y la hora actual del sistema.
 *---------------------------------------------------------*/
void modoReposo(void){
  
  leg_rgb.color = 2;
  osMessageQueuePut(cola_rgb, &leg_rgb, 0, 0);
  
  // Línea 1 del LCD: cabecera
  mensaje_lcd_reposo.length  = sprintf(mensaje_lcd_reposo.BufLCD, "     SBM 2026     ");
  mensaje_lcd_reposo.linea = 1;
  osMessageQueuePut(mid_Msg_LCD, &mensaje_lcd_reposo, 0, 0);

  // Línea 2 del LCD: hora HH:MM:SS
  mensaje_lcd_reposo.length  = sprintf(mensaje_lcd_reposo.BufLCD, "      %02d:%02d:%02d     ", horas, minutos, segundos);
  mensaje_lcd_reposo.linea = 2;
  osMessageQueuePut(mid_Msg_LCD, &mensaje_lcd_reposo, 0, 0);
      
}


/*----------------------------------------------------------
 * MODO MANUAL:
 * Controla L_ref con POT1 y el ciclo PWM del LED con POT2.
 * Activa el LED RGB rojo si |L_med - L_ref_pot| > 250 y
 * actualiza texto y barras gráficas en el LCD.
 *---------------------------------------------------------*/
void modoManual(void){ 

  // POT1 fija la luminosidad de referencia y POT2 el ciclo de trabajo del LED PWM
   L_ref_pot = (uint16_t)datos_pot_recibidos.lux_pot1;
   pwm_mandado.ciclo = (uint8_t)datos_pot_recibidos.ciclo_pot2;
   osMessageQueuePut(cola_pwm, &pwm_mandado, 0, 0);
  
  // Alarma visual en LED RGB rojo si la desviación supera 250 lux
  if((L_med - L_ref_pot > 250) || (L_ref_pot - L_med > 250 )){
    leg_rgb.color = 1;
    statusRGB = osMessageQueuePut(cola_rgb, &leg_rgb, 0, 0);
  } else {
    leg_rgb.color = 0;
    statusRGB = osMessageQueuePut(cola_rgb, &leg_rgb, 0, 0);
  }

  // Línea 1 del LCD: modo y porcentaje PWM
  mensaje_lcd_manual.length  = sprintf(mensaje_lcd_manual.BufLCD, "  M - PWM %d%% ",pwm_mandado.ciclo);
  mensaje_lcd_manual.linea = 1;
  osMessageQueuePut(mid_Msg_LCD, &mensaje_lcd_manual, 0, 0);
  
  // Línea 2 del LCD: hora actual
  mensaje_lcd_manual.length  = sprintf(mensaje_lcd_manual.BufLCD, "      %02d:%02d:%02d", horas, minutos, segundos);
  mensaje_lcd_manual.linea = 2;
  osMessageQueuePut(mid_Msg_LCD, &mensaje_lcd_manual, 0, 0);
  
  // Línea 3 (extremo derecho del LCD): envío empaquetado de L_med y L_ref_pot para las barras
   mensaje_lcd_manual.linea = 3;
   mensaje_lcd_manual.BufLCD[0] = (uint8_t)((uint16_t)L_med & 0xFF);
   mensaje_lcd_manual.BufLCD[1] = (uint8_t)(((uint16_t)L_med >> 8) & 0xFF);
   mensaje_lcd_manual.BufLCD[2] = (uint8_t)((uint16_t)L_ref_pot & 0xFF);
   mensaje_lcd_manual.BufLCD[3] = (uint8_t)(((uint16_t)L_ref_pot >> 8) & 0xFF);
   mensaje_lcd_manual.length = 4;
  osMessageQueuePut(mid_Msg_LCD, &mensaje_lcd_manual, 0, 0);
}


/*----------------------------------------------------------
 * MODO AUTOMÁTICO:
 * Ajusta el ciclo PWM en pasos del 5% para igualar L_med a
 * Lref_global. Activa LED RGB azul si |L_med - Lref| > 250,
 * guarda la medida en el buffer circular y actualiza el LCD.
 *---------------------------------------------------------*/
void modoAuto(void){
  
  // Regulación automática del brillo en incrementos/decrementos del 5%
  if(status_lum == osOK){
    if(L_med < Lref_global){
      // Menos luz de la deseada -> aumentar ciclo PWM
      if (pwm_mandado.ciclo <= 95) {
        pwm_mandado.ciclo += 5;
      } else {
        pwm_mandado.ciclo = 100;
      }
    } else if(L_med > Lref_global){
      // Más luz de la deseada -> reducir ciclo PWM
      if (pwm_mandado.ciclo >= 5) {
        pwm_mandado.ciclo -= 5;
      } else {
        pwm_mandado.ciclo = 0;
      }
    } else if(L_med == Lref_global || L_med == Lref_global + 250 || L_med == Lref_global - 250){
      pwm_mandado.ciclo = pwm_mandado.ciclo;
    }
    osMessageQueuePut(cola_pwm, &pwm_mandado, 0, 0);
    
    // Alarma visual en LED RGB azul si la desviación supera 250 lux
    if((L_med - Lref_global > 250) || (Lref_global - L_med > 250 )){
      leg_rgb.color = 3;
      statusRGB = osMessageQueuePut(cola_rgb, &leg_rgb, 0, 0);
    } else {
      leg_rgb.color = 0;
      statusRGB = osMessageQueuePut(cola_rgb, &leg_rgb, 0, 0);
    }
    
    // Registro de la muestra en el buffer circular de 20 elementos
    guardarMedida(horas, minutos, segundos, L_med, Lref_global, pwm_mandado.ciclo);
  }
  
  // Línea 1 del LCD: modo automático y porcentaje PWM
  mensaje_lcd_auto.length  = sprintf(mensaje_lcd_auto.BufLCD, "  A - PWM %d%% ",pwm_mandado.ciclo);
  mensaje_lcd_auto.linea = 1;
  osMessageQueuePut(mid_Msg_LCD, &mensaje_lcd_auto, 0, 0);
  
  // Línea 2 del LCD: hora actual
  mensaje_lcd_auto.length  = sprintf(mensaje_lcd_auto.BufLCD, "      %02d:%02d:%02d", horas, minutos, segundos);
  mensaje_lcd_auto.linea = 2;
  osMessageQueuePut(mid_Msg_LCD, &mensaje_lcd_auto, 0, 0);
  
  // Línea 3 (extremo derecho del LCD): envío empaquetado de L_med y Lref_global para las barras
   mensaje_lcd_auto.linea = 3;
   mensaje_lcd_auto.BufLCD[0] = (uint8_t)((uint16_t)L_med & 0xFF);
   mensaje_lcd_auto.BufLCD[1] = (uint8_t)(((uint16_t)L_med >> 8) & 0xFF);
   mensaje_lcd_auto.BufLCD[2] = (uint8_t)((uint16_t)Lref_global & 0xFF);
   mensaje_lcd_auto.BufLCD[3] = (uint8_t)(((uint16_t)Lref_global >> 8) & 0xFF);
   mensaje_lcd_auto.length = 4;
  osMessageQueuePut(mid_Msg_LCD, &mensaje_lcd_auto, 0, 0);
  
}


/*----------------------------------------------------------
 * MODO PROGRAMACIÓN (LOCAL POR JOYSTICK):
 * Permite editar hora, minutos, segundos y Lref mediante el
 * joystick haciendo parpadear el campo seleccionado en LCD
 * y confirmando con pulsación corta en CENTER.
 *---------------------------------------------------------*/
void modoProgHora(void){
    
    // Carga inicial de los parámetros actuales al entrar en edición
    if (!editando) {
        GetClock(&h_tmp, &m_tmp, &s_tmp);
        lref_tmp = Lref_global;
        campo_sel = 0;       // Comienza seleccionando las horas
        editando = true;
    }
    
    // Gestión de gestos del joystick
    if (valor_cola_joystick.ValorJoystick != 0) {
        
        if (valor_cola_joystick.ValorJoystick == 5) { // CENTER: confirmar cambios
            if (valor_cola_joystick.TipoPulsacion == 1) { // Pulsación corta
                ModificarReloj(h_tmp, m_tmp, s_tmp);
                Lref_global = lref_tmp;
                valor_cola_joystick.ValorJoystick = 0; 
            }
        }
        else if (valor_cola_joystick.ValorJoystick == 2) { // DERECHA: siguiente campo
            campo_sel = (campo_sel < 3) ? campo_sel + 1 : 0;
            valor_cola_joystick.ValorJoystick = 0;
        }
        else if (valor_cola_joystick.ValorJoystick == 4) { // IZQUIERDA: campo anterior
            campo_sel = (campo_sel > 0) ? campo_sel - 1 : 3;
            valor_cola_joystick.ValorJoystick = 0;
        }
        else if (valor_cola_joystick.ValorJoystick == 1) { // ARRIBA: incrementar valor
            if (campo_sel == 0) h_tmp = (h_tmp < 23) ? h_tmp + 1 : 0;
            if (campo_sel == 1) m_tmp = (m_tmp < 59) ? m_tmp + 1 : 0;
            if (campo_sel == 2) s_tmp = (s_tmp < 59) ? s_tmp + 1 : 0;
            if (campo_sel == 3) lref_tmp = (lref_tmp < 4000) ? lref_tmp + 100 : 4000;
            valor_cola_joystick.ValorJoystick = 0;
        }
        else if (valor_cola_joystick.ValorJoystick == 3) { // ABAJO: decrementar valor
            if (campo_sel == 0) h_tmp = (h_tmp > 0) ? h_tmp - 1 : 23;
            if (campo_sel == 1) m_tmp = (m_tmp > 0) ? m_tmp - 1 : 59;
            if (campo_sel == 2) s_tmp = (s_tmp > 0) ? s_tmp - 1 : 59;
            if (campo_sel == 3) lref_tmp = (lref_tmp > 100) ? lref_tmp - 100 : 100;
            valor_cola_joystick.ValorJoystick = 0;
        }
    }

    // Línea 1 del LCD: título del modo
    mensaje_lcd_programacion.length = sprintf(mensaje_lcd_programacion.BufLCD, "  PROGRAMACION    ");
    mensaje_lcd_programacion.linea = 1;
    osMessageQueuePut(mid_Msg_LCD, &mensaje_lcd_programacion, 0, 0);

    // Línea 2 del LCD: parpadeo a 2 Hz (periodo 500 ms) sobre el campo seleccionado
    bool tick_parpadeo = (osKernelGetTickCount() % 500) < 250; 
    char str_h[3], str_m[3], str_s[3], str_lr[5];
    
    if (campo_sel == 0 && tick_parpadeo) sprintf(str_h, "  "); else sprintf(str_h, "%02d", h_tmp);
    if (campo_sel == 1 && tick_parpadeo) sprintf(str_m, "  "); else sprintf(str_m, "%02d", m_tmp);
    if (campo_sel == 2 && tick_parpadeo) sprintf(str_s, "  "); else sprintf(str_s, "%02d", s_tmp);
    if (campo_sel == 3 && tick_parpadeo) sprintf(str_lr, "    "); else sprintf(str_lr, "%04d", lref_tmp);

    mensaje_lcd_programacion.length = sprintf(mensaje_lcd_programacion.BufLCD, "H %s:%s:%s - Lr %s    ", str_h, str_m, str_s, str_lr);
    mensaje_lcd_programacion.linea = 2;
    osMessageQueuePut(mid_Msg_LCD, &mensaje_lcd_programacion, 0, 0);
}


/*----------------------------------------------------------
 * MODO PROGRAMACIÓN (COMANDOS REMOTOS POR COM-PC):
 * Procesa las tramas recibidas desde el PC para fijar hora,
 * establecer Lref, consultar medidas o borrar el buffer.
 *---------------------------------------------------------*/
void modoProgHora_COM(void){ 
  
  // Consultar la cola de recepción de comandos serie
  status_com_pc = osMessageQueueGet(mid_Msg_RX, &mensaje_com_pc_recibido, NULL, 50);
  
  if(status_com_pc == osOK){
    buffCOM[1] = mensaje_com_pc_recibido.cmd;
    
    switch(buffCOM[1]){
      /*--- Comando: puesta en hora (HH:MM:SS) ---*/
      case (CMD_PUESTA_HORA): 
        mensaje_com_pc_recibido.Buf_RX[mensaje_com_pc_recibido.length] = '\0';
     
        sscanf((char*)mensaje_com_pc_recibido.Buf_RX, "%d:%d:%d", &h_recibida, &m_recibida, &s_recibida);
        ModificarReloj((uint8_t)h_recibida, (uint8_t)m_recibida, (uint8_t)s_recibida);
        
        h_tmp = h_recibida;
        m_tmp = m_recibida;
        s_tmp = s_recibida;
      
        memcpy(mensaje_com_pc_mandado.Buf_TX, mensaje_com_pc_recibido.Buf_RX, mensaje_com_pc_recibido.length);
        mensaje_com_pc_mandado.cmd = CMD_RESPUESTA_PUESTA_HORA;
        mensaje_com_pc_mandado.length = mensaje_com_pc_recibido.length;
        osMessageQueuePut(mid_Msg_TX, &mensaje_com_pc_mandado, 0, 0); 
      break;
      
      /*--- Comando: establecer luminosidad de referencia ---*/
      case (CMD_ESTABLECE_LR):
        mensaje_com_pc_recibido.Buf_RX[mensaje_com_pc_recibido.length] = '\0';
        
        sscanf((char*)mensaje_com_pc_recibido.Buf_RX, "%d", &lref_recibida); 
        Lref_global = (uint16_t)lref_recibida; 
        
        lref_tmp = Lref_global;
        
        memcpy(mensaje_com_pc_mandado.Buf_TX, mensaje_com_pc_recibido.Buf_RX, mensaje_com_pc_recibido.length); 
        mensaje_com_pc_mandado.cmd = CMD_RESPUESTA_ESTABLECE_LR;
        mensaje_com_pc_mandado.length = mensaje_com_pc_recibido.length;
        osMessageQueuePut(mid_Msg_TX, &mensaje_com_pc_mandado, 0, 0);
      break;
      
      /*--- Comando: volcar historial de medidas almacenadas ---*/
      case (CMD_GET_MEDIDAS): 
        if (num_medidas == 0) {
            const char* msg_vacio = "No hay medidas almacenadas\r\n";
            
            memcpy(mensaje_com_pc_mandado.Buf_TX, msg_vacio, strlen(msg_vacio));
            mensaje_com_pc_mandado.cmd = CMD_RESPUESTA_GET_MEDIDAS; 
            mensaje_com_pc_mandado.length = strlen(msg_vacio);
            
            osMessageQueuePut(mid_Msg_TX, &mensaje_com_pc_mandado, 0, 100);
            osDelay(60); 
            
        } else {
            for(int i=0; i<num_medidas; i++){
              memcpy(mensaje_com_pc_mandado.Buf_TX, buffer_medidas[i].BufCircular, buffer_medidas[i].length); 
              mensaje_com_pc_mandado.cmd = CMD_RESPUESTA_GET_MEDIDAS;
              mensaje_com_pc_mandado.length = buffer_medidas[i].length;
              
              osMessageQueuePut(mid_Msg_TX, &mensaje_com_pc_mandado, 0, 100); 
              osDelay(60); 
            }
        }
      break;
      
      /*--- Comando: vaciar el buffer circular de medidas ---*/
      case (CMD_DEL_MEDIDAS):
        for(int i=0; i<num_medidas; i++){
          memset(buffer_medidas[i].BufCircular, 0, sizeof(buffer_medidas[i].BufCircular));
          buffer_medidas[i].length = 0;
          
        }
        num_medidas = 0;
        indice_medidas = 0;
        memset(mensaje_com_pc_mandado.Buf_TX, 0, sizeof(mensaje_com_pc_mandado.Buf_TX));
        mensaje_com_pc_mandado.cmd = CMD_RESPUESTA_DEL_MEDIDAS;
        mensaje_com_pc_mandado.length = 0;
        osMessageQueuePut(mid_Msg_TX, &mensaje_com_pc_mandado, 0, 0);
      break;
    }
  } 
    
}


/*==========================================================
=              GESTIÓN DEL BUFFER CIRCULAR                  =
==========================================================*/

void guardarMedida(uint8_t h_actual, uint8_t m_actual, uint8_t s_actual, float L_med_buffer, float L_ref_buffer, uint8_t pwm){
  // Formatea y almacena la muestra en la posición actual del buffer circular (20 posiciones)
  buffer_medidas[indice_medidas].length = sprintf(buffer_medidas[indice_medidas].BufCircular, "  %02d:%02d:%02d--Lmed:%.3f--Lref:%.3f--PWM:%d%%\r\n", h_actual, m_actual, s_actual, L_med_buffer, L_ref_buffer, pwm);

  indice_medidas++;
  
  if(indice_medidas >= 20){
    indice_medidas = 0;
  } 
  if(num_medidas < 20){
    num_medidas++;
  }
}