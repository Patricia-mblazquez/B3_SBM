#include <stdio.h>
#include "cmsis_os2.h"
#include "principal.h"
#include "clock.h"
#include "i2c_bus.h"
#include "joystick.h"
#include "lcd.h"
#include "pwm.h"
#include "rgb.h"
#include "com.h"

/* Si tu fuente del LCD tiene los simbolos, usa "\xAA" y "\xBA" */
#define SIM_ORD            "a"
#define SIM_GRADO          "o"

#define LCD_LINEA1         1U      /* ajusta si tu lcd.c numera desde 0 */
#define LCD_LINEA2         2U

#define PERIODO_SONDEO_MS  50U     /* cada cuanto se comprueba el reloj */
#define TIMEOUT_I2C_MS     100U
#define INA_ARRANQUE_MS    10U     /* margen para la primera conversion */


typedef enum { MODO_REPOSO, MODO_MEDIDA, MODO_CONFIG } modo_t;
typedef enum { VISTA_IV, VISTA_I_MAXMIN, VISTA_V_MAXMIN, NUM_VISTAS } vista_t;
typedef enum { CAMPO_H, CAMPO_M, CAMPO_S, NUM_CAMPOS } campo_t;

typedef struct { uint32_t h, m, s; } hora_t;
typedef struct {
  float   actual, max, min;
  uint8_t hay_registro;            /* 0 tras reset: max/min sin iniciar */
} magnitud_t;

static modo_t     modo;
static vista_t    vista;
static campo_t    campo;
static hora_t     edicion;         /* copia que se edita en CONFIGURACION */
static magnitud_t corriente, tension;
static float      temperatura;
static uint32_t   tick_ina_activado;

static void ThPrincipal(void *arg);
static const osThreadAttr_t attr_principal = {
  .name = "principal",
  .stack_size = 1024               /* snprintf con float consume pila */
};

/* ------------------------------------------------------------------ */
/* Salidas hacia los modulos                                          */
/* ------------------------------------------------------------------ */
static void lcd_linea(uint8_t linea, const char *texto,
                      uint8_t sub_ini, uint8_t sub_len)
{
  MSGQUEUE_LCD_t msg = { .linea = linea, .sub_ini = sub_ini, .sub_len = sub_len };
  snprintf((char *)msg.Buf, sizeof msg.Buf, "%s", texto);
  osMessageQueuePut(q_lcd, &msg, 0U, 50U);
}

static void bip(TipoBip_t tipo)
{
  mensaje_PWM msg = { .bip = tipo };
  osMessageQueuePut(q_PWM, &msg, 0U, 0U);
}

/* Parpadea el/los colores indicados (1 = activo) y apaga el resto */
static void led(uint8_t r, uint8_t g, uint8_t b, uint16_t semiperiodo_ms)
{
  mensaje_RGB msg = { .R = r, .G = g, .B = b, .semiperiodo_ms = semiperiodo_ms };
  osMessageQueuePut(q_RGB, &msg, 0U, 10U);
}

/* Envia una peticion al bus I2C y espera SU respuesta (el modulo I2C contesta
   tambien a las escrituras). Descarta respuestas que no correspondan. */
static int i2c_transaccion(const I2C_MsgIn_t *req, float *valor)
{
  I2C_MsgOut_t res;
  uint32_t t0 = osKernelGetTickCount();

  osMessageQueueReset(q_I2C_out);          /* descarta respuestas atrasadas */
  if (osMessageQueuePut(q_I2C_in, req, 0U, TIMEOUT_I2C_MS) != osOK)
    return 0;

  for (;;) {
    uint32_t usado = osKernelGetTickCount() - t0;
    if (usado >= TIMEOUT_I2C_MS)
      return 0;
    if (osMessageQueueGet(q_I2C_out, &res, NULL, TIMEOUT_I2C_MS - usado) != osOK)
      return 0;
    if (res.sensor == req->sensor && res.command == req->command) {
      if (valor) *valor = res.data_rx;
      return 1;
    }
  }
}

static void ina_escribir(uint8_t reg, uint16_t dato)
{
  I2C_MsgIn_t req = { .operation = I2C_WRITE, .sensor = SENSOR_INA226,
                      .command = reg, .data_tx = dato };
  i2c_transaccion(&req, NULL);
}

static int i2c_leer(I2C_Sensor_t sensor, uint8_t reg, float *valor)
{
  I2C_MsgIn_t req = { .operation = I2C_READ, .sensor = sensor,
                      .command = reg, .data_tx = 0U };
  return i2c_transaccion(&req, valor);
}

/* ------------------------------------------------------------------ */
/* Hora (variables globales compartidas con clock.c)                  */
/* ------------------------------------------------------------------ */
static hora_t leer_hora(void)
{
  hora_t t;
  osKernelLock();                  /* lectura coherente de las tres */
  t.h = horas; t.m = minutos; t.s = segundos;
  osKernelUnlock();
  return t;
}

static void escribir_hora(hora_t t)
{
  osKernelLock();
  horas = t.h; minutos = t.m; segundos = t.s;
  osKernelUnlock();
}

/* ------------------------------------------------------------------ */
/* Medidas                                                            */
/* ------------------------------------------------------------------ */
static void registrar(magnitud_t *m, float v)
{
  m->actual = v;
  if (!m->hay_registro) {
    m->max = m->min = v;
    m->hay_registro = 1U;
  } else {
    if (v > m->max) m->max = v;
    if (v < m->min) m->min = v;
  }
}

static void borrar_maxmin(magnitud_t *m)
{
  m->max = m->min = 0.0f;          /* se muestra 0 hasta la siguiente muestra */
  m->hay_registro = 0U;
}

/* ------------------------------------------------------------------ */
/* Representacion en el LCD segun modo y vista                        */
/* ------------------------------------------------------------------ */
static void pintar(void)
{
  char l1[40], l2[40];
  hora_t t = leer_hora();

  switch (modo) {
    case MODO_REPOSO:
      snprintf(l1, sizeof l1, "SBM 2026 T" SIM_ORD " %.1f " SIM_GRADO "C",
               temperatura);
      snprintf(l2, sizeof l2, "      %02u:%02u:%02u",
               (unsigned)t.h, (unsigned)t.m, (unsigned)t.s);
      lcd_linea(LCD_LINEA1, l1, 0U, 0U);
      lcd_linea(LCD_LINEA2, l2, 0U, 0U);
      break;

    case MODO_MEDIDA:
      snprintf(l1, sizeof l1, "%02u:%02u:%02u T" SIM_ORD ": %.1f " SIM_GRADO "C",
               (unsigned)t.h, (unsigned)t.m, (unsigned)t.s, temperatura);
      if (vista == VISTA_IV)
        snprintf(l2, sizeof l2, "I: %.2f mA V: %.2f V",
                 corriente.actual, tension.actual);
      else if (vista == VISTA_I_MAXMIN)
        snprintf(l2, sizeof l2, "Imax:%.2f Imin:%.2f mA",
                 corriente.max, corriente.min);
      else
        snprintf(l2, sizeof l2, "Vmax:%.2f Vmin:%.2f V",
                 tension.max, tension.min);
      lcd_linea(LCD_LINEA1, l1, 0U, 0U);
      lcd_linea(LCD_LINEA2, l2, 0U, 0U);
      break;

    case MODO_CONFIG:
      snprintf(l2, sizeof l2, "%02u:%02u:%02u",
               (unsigned)edicion.h, (unsigned)edicion.m, (unsigned)edicion.s);
      lcd_linea(LCD_LINEA1, "PROGRAMAR HORA", 0U, 0U);
      /* "hh:mm:ss": cada campo empieza en 0, 3 o 6 */
      lcd_linea(LCD_LINEA2, l2, (uint8_t)(campo * 3), 2U);
      break;
  }
}

/* ------------------------------------------------------------------ */
/* Cambio de modo: acciones de entrada                                */
/* ------------------------------------------------------------------ */
static void entrar_modo(modo_t nuevo)
{
  modo = nuevo;

  switch (modo) {
    case MODO_REPOSO:
      ina_escribir(INA226_REG_CONFIG, INA226_CFG_PWRDOWN);
      led(1U, 0U, 0U, 1000U);                  /* rojo 1 s / 1 s */
      break;

    case MODO_MEDIDA:
      vista = VISTA_IV;
      corriente.actual = tension.actual = 0.0f;
      ina_escribir(INA226_REG_CONFIG, INA226_CFG_CONT);
      tick_ina_activado = osKernelGetTickCount();
      led(0U, 1U, 0U, 500U);                   /* verde 500 ms */
      break;

    case MODO_CONFIG:
      ina_escribir(INA226_REG_CONFIG, INA226_CFG_PWRDOWN);
      campo = CAMPO_H;
      edicion = leer_hora();
      led(0U, 0U, 1U, 300U);                   /* azul 300 ms */
      break;
  }
  pintar();
}

/* ------------------------------------------------------------------ */
/* Tareas de cada segundo                                             */
/* ------------------------------------------------------------------ */
static void tarea_segundo(void)
{
  float valor, i, v;

  if (modo == MODO_CONFIG)         /* sin adquisicion ni envios */
    return;

  if (i2c_leer(SENSOR_LM75B, LM75B_REG_TEMP, &valor))
    temperatura = valor;

  if (modo == MODO_MEDIDA &&
      osKernelGetTickCount() - tick_ina_activado >= INA_ARRANQUE_MS &&
      i2c_leer(SENSOR_INA226, INA226_REG_CURRENT, &i) &&
      i2c_leer(SENSOR_INA226, INA226_REG_BUS_VOLTAGE, &v)) {
    char msg[64];
    hora_t t = leer_hora();

    registrar(&corriente, i);
    registrar(&tension, v);

    snprintf(msg, sizeof msg,
             "%02u:%02u:%02u-->I:%.2f mA V:%.2f V\r\n",
             (unsigned)t.h, (unsigned)t.m, (unsigned)t.s, i, v);
    osMessageQueuePut(q_COM, &msg, 0U, 0U);
  }
  pintar();
}

/* ------------------------------------------------------------------ */
/* Joystick                                                           */
/* ------------------------------------------------------------------ */
static void teclas_medida(uint8_t tecla)
{
  switch (tecla) {
    case JOY_RIGHT: vista = (vista_t)((vista + 1) % NUM_VISTAS);              break;
    case JOY_LEFT:  vista = (vista_t)((vista + NUM_VISTAS - 1) % NUM_VISTAS); break;
    case JOY_UP:    borrar_maxmin(&corriente);                                break;
    case JOY_DOWN:  borrar_maxmin(&tension);                                  break;
    default:        return;        /* CENTER corta: reservada */
  }
  pintar();
}

static void modificar_campo(int paso)
{
  if (campo == CAMPO_H)      edicion.h = (edicion.h + 24U + (uint32_t)paso) % 24U;
  else if (campo == CAMPO_M) edicion.m = (edicion.m + 60U + (uint32_t)paso) % 60U;
  else                       edicion.s = (edicion.s + 60U + (uint32_t)paso) % 60U;
}

static void teclas_config(uint8_t tecla)
{
  switch (tecla) {
    case JOY_RIGHT:  campo = (campo_t)((campo + 1) % NUM_CAMPOS);              break;
    case JOY_LEFT:   campo = (campo_t)((campo + NUM_CAMPOS - 1) % NUM_CAMPOS); break;
    case JOY_UP:     modificar_campo(+1);                                      break;
    case JOY_DOWN:   modificar_campo(-1);                                      break;
    case JOY_CENTER: escribir_hora(edicion);                                   break;
    default:         return;
  }
  pintar();
}

static void atender_joystick(const mensaje_joystick *joy)
{
  if (joy->es_larga) {
    if (joy->gesto == JOY_CENTER) {          /* REPOSO -> MEDIDA -> CONFIG -> REPOSO */
      bip(BIP_DOBLE_AVISO);
      entrar_modo(modo == MODO_REPOSO ? MODO_MEDIDA :
                  modo == MODO_MEDIDA ? MODO_CONFIG : MODO_REPOSO);
    } else {
      bip(BIP_CORTO_OK);                     /* pulsacion larga sin efecto */
    }
    return;
  }

  bip(BIP_CORTO_OK);                         /* bip en cualquier pulsacion */
  if (modo == MODO_MEDIDA)      teclas_medida(joy->gesto);
  else if (modo == MODO_CONFIG) teclas_config(joy->gesto);
  /* en REPOSO se ignoran las pulsaciones cortas */
}

/* ------------------------------------------------------------------ */
/* Thread principal                                                   */
/* ------------------------------------------------------------------ */
static void ThPrincipal(void *arg)
{
  mensaje_joystick joy;
  uint32_t ultimo_segundo = 0xFFFFFFFFU;     /* fuerza una primera adquisicion */

  (void)arg;
  ina_escribir(INA226_REG_CALIBRATION, INA226_CAL_VALUE);
  entrar_modo(MODO_REPOSO);

  for (;;) {
    if (osMessageQueueGet(q_joy, &joy, NULL, PERIODO_SONDEO_MS) == osOK)
      atender_joystick(&joy);

    uint32_t s = segundos;
    if (s != ultimo_segundo) {
      ultimo_segundo = s;
      tarea_segundo();
    }
  }
}

int Init_Principal(void)
{
  if (Init_Thclock() || Init_Thjoy() || Init_Th_I2C() || Init_Th_LCD() ||
      Init_ThPWM()   || Init_ThRGB() || Init_Thcom())
    return -1;

  return osThreadNew(ThPrincipal, NULL, &attr_principal) ? 0 : -1;
}
