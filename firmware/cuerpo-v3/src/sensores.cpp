// sensores.cpp
//   Cada sensor es una entrada con su bloque de filtro, como en un PLC:
//   antirrebote, flanco, histéresis, tiempo de espera y prioridad.
//   Si un sensor no responde al arrancar, se desactiva y el resto sigue.
#include "sensores.h"
#include "config.h"
#include "gestos.h"
#include "protocolo.h"
#include "modo.h"
#include <Wire.h>
#include <Adafruit_MCP23X17.h>
#include <VL53L0X.h>
#include <VL53L1X.h>

static Adafruit_MCP23X17 mcp;
static VL53L0X tofPiso;      // inferior: ¿está sobre la mesa?
static VL53L1X tofFrente;    // frontal: ¿alguien se acerca?
static bool mcpOk = false, pisoOk = false, frenteOk = false, mpuOk = false;

// ---------- Evento -> la cabeza se entera + el cuerpo reacciona ----------
// El modo puede cambiar el gesto (de noche solo se acomoda, en foco no baila).
static void evento(const char* nombreHead, const char* donde, const char* gesto, int prioridad) {
  enviarEvento(nombreHead, donde);
  String g = gestoSegunModo(gesto, nombreHead);
  if (g.length()) pedirGesto(g, prioridad, DESDE_SENSOR);
}

// ---------- TOUCH ----------
struct Touch {
  const char* donde; const char* gesto; int pinMcp;
  bool estable, ultimo; unsigned long tCambio, tEvento;
};
static Touch touches[] = {
  {"cabeza",    "touch_cabeza",    MCP_T_CABEZA,    false, false, 0, 0},
  {"espalda",   "touch_espalda",   MCP_T_ESPALDA,   false, false, 0, 0},
  {"barriga",   "touch_barriga",   MCP_T_BARRIGA,   false, false, 0, 0},
  {"brazo_izq", "touch_brazo_izq", MCP_T_BRAZO_IZQ, false, false, 0, 0},
  {"brazo_der", "touch_brazo",     MCP_T_BRAZO_DER, false, false, 0, 0},
};

static void leerTouches(unsigned long ahora) {
  if (!mcpOk) return;
  uint8_t gpa = mcp.readGPIOA();                    // 1 lectura I2C = 5 touch
  for (Touch& t : touches) {
    bool v = gpa & (1 << t.pinMcp);                 // TTP223: HIGH = tocado
    if (v != t.ultimo) { t.ultimo = v; t.tCambio = ahora; }
    if (v != t.estable && ahora - t.tCambio >= ANTIRREBOTE_MS) {
      t.estable = v;
      if (v && ahora - t.tEvento >= ESPERA_TOUCH_MS) {     // flanco de subida
        t.tEvento = ahora;
        evento("TOUCH", t.donde, t.gesto, P_TOQUE);
      }
    }
  }
}

// ---------- PRESIÓN (FSR con resistencia de 10 kΩ, doc A4) ----------
//   Tomarle la mano 3 s seguidos = "te extraño" (doc A14): manda HOLD y la
//   cabeza se lo pasa al otro robot. Aquí solo hace cariño.
static bool fsrApretado = false, manoLargaAvisada = false;
static unsigned long tFsr = 0, tApreto = 0;
static int fsrPct = 0;

static void leerPresion(unsigned long ahora) {
  fsrPct = analogRead(PIN_FSR) * 100 / 4095;
  if (!fsrApretado && fsrPct >= FSR_ON_PCT) {
    fsrApretado = true; tApreto = ahora; manoLargaAvisada = false;
    if (ahora - tFsr >= 2000) { tFsr = ahora; evento("PRESSURE", "mano", "pressure", P_TOQUE); }
  } else if (fsrApretado && fsrPct <= FSR_OFF_PCT) {
    fsrApretado = false;
  } else if (fsrApretado && !manoLargaAvisada && ahora - tApreto >= MANO_LARGA_MS) {
    manoLargaAvisada = true;
    evento("HOLD", "mano", "touch_espalda", P_ALERTA);    // cariño mientras le toma la mano
  }
}

// ---------- LEVANTADO (VL53L0X inferior) ----------
// Al arrancar mide la distancia a la mesa (promedio) y la usa de referencia.
static int mesaMm = -1, pisoMm = 0;
static long sumaMesa = 0; static int nMesa = 0;
static bool levantado = false;
static unsigned long tLejos = 0;            // desde cuándo ve el piso lejos
// Del MPU6050 (más abajo): si está caída, el ToF de abajo mira de lado y
// vería "lejos" aunque nadie la levantó.
static bool caida = false;                  // quedó tirada
static float inclinacion = 0;               // grados (para diag)

static void leerPiso(unsigned long ahora) {
  if (!pisoOk) return;
  if ((tofPiso.readReg(VL53L0X::RESULT_INTERRUPT_STATUS) & 0x07) == 0) return;  // aún sin dato
  uint16_t mm = tofPiso.readRangeContinuousMillimeters();   // ya está listo: no espera
  if (mm == 65535) return;
  pisoMm = mm;
  if (mesaMm < 0) {                                       // calibración inicial
    sumaMesa += mm;
    if (++nMesa >= 20) { mesaMm = sumaMesa / nMesa; Serial.printf("[piso] mesa = %d mm\n", mesaMm); }
    return;
  }
  // Levantada = piso lejos 400 ms seguidos y derechita (si se está
  // cayendo, el ToF mira de lado: eso lo resuelve la CAÍDA, no esto).
  bool lejos = pisoMm > mesaMm + PISO_SUBE_MM;
  if (!lejos || caida || inclinacion > PARADA_GRADOS) tLejos = 0;
  else if (tLejos == 0) tLejos = ahora;
  if (!levantado && tLejos != 0 && ahora - tLejos >= 400) {
    levantado = true;
    evento("LIFTED", "base", "lifted", P_ALERTA);
  } else if (levantado && pisoMm < mesaMm + PISO_BAJA_MM) {
    levantado = false;
    evento("PLACED", "base", "placed", P_ALERTA);
  }
}

// ---------- PROXIMIDAD (VL53L1X frontal) ----------
static bool alguienCerca = false;
static unsigned long tProx = 0;
static int frenteMm = 4000;

static void leerFrente(unsigned long ahora) {
  if (!frenteOk || !tofFrente.dataReady()) return;
  frenteMm = tofFrente.read(false);                       // no bloquea
  if (tofFrente.ranging_data.range_status != VL53L1X::RangeValid) frenteMm = 4000;
  if (!alguienCerca && frenteMm < CERCA_MM) {
    alguienCerca = true;
    if (ahora - tProx >= 5000 && !levantado) { tProx = ahora; evento("PROXIMITY", "frente", "proximity", P_PROXIMIDAD); }
  } else if (alguienCerca && frenteMm > LEJOS_MM) {
    alguienCerca = false;
  }
}

// ---------- SACUDIDA (MPU6050, registros directos) ----------
static float aPrev = 1.0f, aG = 1.0f;
static int golpes = 0;
static unsigned long tPrimerGolpe = 0, tShake = 0;
static unsigned long tInclinada = 0, tDerecha = 0, tQuieta = 0;

static void leerMovimiento(unsigned long ahora) {
  if (!mpuOk) return;
  Wire.beginTransmission(DIR_MPU);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return;
  if (Wire.requestFrom(DIR_MPU, (uint8_t)6) != 6) return;
  int16_t ax = (Wire.read() << 8) | Wire.read();
  int16_t ay = (Wire.read() << 8) | Wire.read();
  int16_t az = (Wire.read() << 8) | Wire.read();
  aG = sqrtf((float)ax * ax + (float)ay * ay + (float)az * az) / 16384.0f;  // ±2 g

  if (fabsf(aG - aPrev) > CAIDA_QUIETA_G) tQuieta = ahora;   // se movió
  if (fabsf(aG - aPrev) > SACUDIDA_DELTA_G) {
    if (golpes == 0 || ahora - tPrimerGolpe > 1500) { golpes = 0; tPrimerGolpe = ahora; }
    golpes++;
  }
  aPrev = aG;
  if ((golpes >= 3 || aG > SACUDIDA_FUERTE_G) && ahora - tShake >= 3000) {
    tShake = ahora; golpes = 0;
    evento("SHAKE", "torso", "shake", P_ALERTA);
  }

  // ---------- CAÍDA: ¿cuánto se inclinó el eje "arriba"? ----------
  // Solo con la aceleración casi quieta (~1 g): si la están sacudiendo no sirve.
  if (aG < 0.7f || aG > 1.3f) return;
  int16_t ejes[3] = {ax, ay, az};
  float coseno = MPU_SIGNO_ARRIBA * ejes[MPU_EJE_ARRIBA] / 16384.0f / aG;
  if (coseno > 1) coseno = 1;
  if (coseno < -1) coseno = -1;
  inclinacion = acosf(coseno) * 57.2958f;
  if (!caida) {
    // Tirada = inclinada y quieta un rato (en la mano siempre tiembla un poco).
    if (inclinacion > CAIDA_GRADOS) {
      if (tInclinada == 0) tInclinada = ahora;
      if (ahora - tInclinada >= CAIDA_MS && ahora - tQuieta >= CAIDA_MS) {
        caida = true; tDerecha = 0;
        levantado = false; tLejos = 0;          // no era que la levantaron
        evento("FALL", "torso", "fall", P_ALERTA);
      }
    } else {
      tInclinada = 0;
    }
  } else {
    if (inclinacion < PARADA_GRADOS) {
      if (tDerecha == 0) tDerecha = ahora;
      if (ahora - tDerecha >= PARADA_MS) {
        caida = false; tInclinada = 0;
        evento("RIGHTED", "torso", "righted", P_ALERTA);
      }
    } else {
      tDerecha = 0;
    }
  }
}

// ---------- Arranque ----------
static bool existe(uint8_t dir) {
  Wire.beginTransmission(dir);
  return Wire.endTransmission() == 0;
}

void iniciarSensores() {
  analogReadResolution(12);
  Wire.begin(PIN_SDA, PIN_SCL, 400000);

  // MCP23017: touch en GPA0..4 como entradas; GPB0 = XSHUT del ToF frontal
  mcpOk = mcp.begin_I2C(DIR_MCP, &Wire);
  if (mcpOk) {
    for (Touch& t : touches) mcp.pinMode(t.pinMcp, INPUT);
    mcp.pinMode(MCP_XSHUT_FRENTE, OUTPUT);
    mcp.digitalWrite(MCP_XSHUT_FRENTE, LOW);         // frontal apagado
    delay(10);
  }

  // ToF inferior: no tiene XSHUT, así que puede estar en 0x29 (arranque
  // en frío) o ya en 0x30 (reinicio sin cortar energía). setAddress()
  // escribe en 0x29: si ya estaba en 0x30 nadie responde y solo queda
  // anotada la dirección nueva. Por eso sirve en los dos casos.
  tofPiso.setTimeout(100);
  if (existe(0x29) || existe(DIR_TOF_PISO)) {
    tofPiso.setAddress(DIR_TOF_PISO);
    pisoOk = tofPiso.init();
    if (pisoOk) tofPiso.startContinuous(50);
  }

  // ToF frontal: se enciende recién ahora (sale de XSHUT en 0x29) y se mueve a 0x31.
  if (mcpOk) {
    mcp.digitalWrite(MCP_XSHUT_FRENTE, HIGH);
    delay(10);
    tofFrente.setTimeout(100);
    if (existe(0x29)) {
      tofFrente.setAddress(DIR_TOF_FREN);
      frenteOk = tofFrente.init();
      if (frenteOk) {
        tofFrente.setDistanceMode(VL53L1X::Short);
        tofFrente.startContinuous(50);
      }
    }
  }

  // MPU6050: despertar (registro 0x6B = 0)
  if (existe(DIR_MPU)) {
    Wire.beginTransmission(DIR_MPU);
    Wire.write(0x6B); Wire.write(0);
    mpuOk = (Wire.endTransmission() == 0);
  }

  Serial.printf("Sensores: MCP23017 %s | ToF piso %s | ToF frente %s | MPU6050 %s\n",
                mcpOk ? "OK" : "NO", pisoOk ? "OK" : "NO", frenteOk ? "OK" : "NO", mpuOk ? "OK" : "NO");
}

void leerSensores(unsigned long ahora) {
  leerTouches(ahora);
  leerPresion(ahora);
  leerPiso(ahora);
  leerFrente(ahora);
  leerMovimiento(ahora);

  static unsigned long tDiag = 0;          // "diag": lecturas para calibrar
  if (modoDiag && ahora - tDiag >= 500) {
    tDiag = ahora;
    Serial.printf("[diag] touch=%d%d%d%d%d fsr=%d%% piso=%dmm (mesa %d) frente=%dmm a=%.2fg incl=%.0f%s\n",
      touches[0].estable, touches[1].estable, touches[2].estable, touches[3].estable, touches[4].estable,
      fsrPct, pisoMm, mesaMm, frenteMm, aG, inclinacion, caida ? " CAIDA" : "");
  }
}
