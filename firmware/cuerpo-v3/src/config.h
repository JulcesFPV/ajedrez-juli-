// =====================================================================
//  config.h  –  TODO lo que se ajusta está aquí (como la tabla de
//  parámetros de un PLC). Pines según el documento maestro, sección A4.
// =====================================================================
#pragma once
#include <Arduino.h>

// ---------- Pines del XIAO ESP32S3 (número de GPIO) ----------
const int PIN_FSR        = 1;    // D0  – FSR de la mano (ADC)
const int PIN_YAW        = 2;    // D1  – servo yaw (cabeza dice "no")
const int PIN_PITCH      = 4;    // D3  – servo pitch (cabeza dice "sí")
const int PIN_SDA        = 5;    // D4  – I2C
const int PIN_SCL        = 6;    // D5  – I2C
const int PIN_UART_TX    = 43;   // D6  – hacia la cabeza (Waveshare GPIO18)
const int PIN_UART_RX    = 44;   // D7  – desde la cabeza (Waveshare GPIO17)
const int PIN_BRAZO_IZQ  = 7;    // D8
const int PIN_BRAZO_DER  = 8;    // D9
const int PIN_VIBRA      = 9;    // D10 – módulo de vibración
const int PIN_CORAZON    = 3;    // D2  – LED WS2812B del corazón [Propuesta doc A14, sin aprobar]
// El corte de servos pasaría al MCP23017 GPB1 (doc A14). Todavía no se usa.

// ---------- Direcciones I2C (doc A4) ----------
const uint8_t DIR_MCP      = 0x20;
const uint8_t DIR_MPU      = 0x68;
const uint8_t DIR_TOF_PISO = 0x30;   // VL53L0X inferior (arranca en 0x29)
const uint8_t DIR_TOF_FREN = 0x31;   // VL53L1X frontal  (arranca en 0x29)

// ---------- MCP23017: qué hay en cada pin ----------
// GPA0..GPA4 = touch TTP223 (pines 0..4); GPB0 = XSHUT del ToF frontal (pin 8)
const int MCP_T_CABEZA = 0, MCP_T_ESPALDA = 1, MCP_T_BARRIGA = 2;
const int MCP_T_BRAZO_IZQ = 3, MCP_T_BRAZO_DER = 4;
const int MCP_XSHUT_FRENTE = 8;
const int MCP_CORTE_SERVOS = 9;      // GPB1 [Propuesta doc A14]: aún no se usa

// ---------- Tiempos del "scan" ----------
const unsigned long CICLO_SERVOS_MS   = 20;
const unsigned long CICLO_SENSORES_MS = 20;
const unsigned long ABURRIDA_MS       = 180000;  // modo Mascota: 3 min (la cabeza lo puede cambiar)
const unsigned long ABURRIDA_ESTUDIO_MS = 600000; // modo Estudio fuera del horario: 10 min

// ---------- Umbrales de sensores  [CALIBRAR EN EL ROBOT] ----------
const unsigned long ANTIRREBOTE_MS  = 30;
const unsigned long ESPERA_TOUCH_MS = 1500;
const int   FSR_ON_PCT  = 40, FSR_OFF_PCT = 25;     // histéresis presión
const int   PISO_SUBE_MM = 30, PISO_BAJA_MM = 15;   // sobre la distancia "en la mesa"
const int   CERCA_MM = 150, LEJOS_MM = 300;         // proximidad frontal
const unsigned long MANO_LARGA_MS = 3000;          // tomar la mano 3 s = "te extraño"
const float SACUDIDA_DELTA_G = 0.5f, SACUDIDA_FUERTE_G = 2.0f;
// Caída: el eje "arriba" del MPU6050 se inclina más de CAIDA_GRADOS durante
// CAIDA_MS (y no está en el aire). Vuelve a estar de pie bajo PARADA_GRADOS.
// MPU_EJE_ARRIBA: 0 = X, 1 = Y, 2 = Z (cómo quedó montado)  [CALIBRAR]
const int   MPU_EJE_ARRIBA = 2;
const float MPU_SIGNO_ARRIBA = 1.0f;               // -1 si el chip quedó al revés
const float CAIDA_GRADOS = 55.0f, PARADA_GRADOS = 30.0f;
const unsigned long CAIDA_MS = 1000, PARADA_MS = 1500;
const float CAIDA_QUIETA_G = 0.08f;               // más que esto = se está moviendo

// ---------- Comunicación ----------
const long BAUD = 115200;
const unsigned long LATIDO_MS        = 500;    // heartbeat hacia la cabeza
const unsigned long CABEZA_TIMEOUT_MS = 2000;  // sin noticias -> estado seguro

// ---------- Corazón LED (doc A14) ----------
const int CORAZON_LEDS       = 1;    // 1 LED suelto, o 7 si es un anillo
const int CORAZON_BRILLO_MAX = 25;   // % del máximo: cuida consumo y ojos
