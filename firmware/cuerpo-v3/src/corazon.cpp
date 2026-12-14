// corazon.cpp – el corazón late según lo que la cabeza decida (ánimo, modo)
#include "corazon.h"
#include "config.h"
#include <Adafruit_NeoPixel.h>

static Adafruit_NeoPixel led(CORAZON_LEDS, PIN_CORAZON, NEO_GRB + NEO_KHZ800);
static EstiloCorazon fondo  = {C_LATIDO, 0xFF3060, 60, 50};   // rosado, tranquilo
static EstiloCorazon efecto = fondo;
static unsigned long finEfecto = 0;        // 0 = sin efecto temporal
static unsigned long tInicio = 0;          // para la fase del latido
static const char* NOMBRES[] = {"apagado", "fijo", "latido", "respira", "arcoiris"};

void iniciarCorazon() {
  led.begin();
  led.clear();
  led.show();
}

void corazonFijar(const EstiloCorazon& e) { fondo = e; if (!finEfecto) tInicio = millis(); }

void corazonTemporal(const EstiloCorazon& e, unsigned long ms) {
  efecto = e; finEfecto = millis() + ms; if (!finEfecto) finEfecto = 1; tInicio = millis();
}

const char* nombreModoCorazon() { return NOMBRES[(finEfecto ? efecto : fondo).modo]; }

// Pulso doble "pum-pum" de un corazón: dos golpes cortos y una pausa.
static float latido(float fase) {               // fase 0..1 dentro de un latido
  float p1 = expf(-powf((fase - 0.10f) / 0.05f, 2));
  float p2 = 0.6f * expf(-powf((fase - 0.32f) / 0.06f, 2));
  return 0.12f + 0.88f * (p1 + p2 > 1 ? 1 : p1 + p2);
}

static uint32_t escalar(uint32_t c, float k) {
  return led.Color(((c >> 16) & 0xFF) * k, ((c >> 8) & 0xFF) * k, (c & 0xFF) * k);
}

void actualizarCorazon(unsigned long ahora) {
  if (finEfecto && (long)(ahora - finEfecto) >= 0) { finEfecto = 0; tInicio = ahora; }
  const EstiloCorazon& e = finEfecto ? efecto : fondo;
  float tope = e.brillo / 100.0f * CORAZON_BRILLO_MAX / 100.0f;
  unsigned long t = ahora - tInicio;
  uint32_t color = 0;

  switch (e.modo) {
    case C_APAGADO:  color = 0; break;
    case C_FIJO:     color = escalar(e.color, tope); break;
    case C_LATIDO: {
      unsigned long periodo = 60000UL / (e.bpm ? e.bpm : 60);
      color = escalar(e.color, tope * latido((t % periodo) / (float)periodo));
      break;
    }
    case C_RESPIRA: {                            // ~6 s por respiración
      float k = 0.5f - 0.5f * cosf(2 * PI * (t % 6000) / 6000.0f);
      color = escalar(e.color, tope * (0.05f + 0.95f * k));
      break;
    }
    case C_ARCOIRIS: {
      uint32_t rgb = led.ColorHSV((t * 30) & 0xFFFF);
      color = escalar(rgb, tope);
      break;
    }
  }
  for (int i = 0; i < CORAZON_LEDS; i++) led.setPixelColor(i, color);
  led.show();                                    // ~30 µs por LED: no molesta al scan
}

// --- lector mínimo de JSON plano (como en protocolo.cpp) ---
static String texto(const String& j, const char* k) {
  int i = j.indexOf(String("\"") + k + "\"");  if (i < 0) return "";
  i = j.indexOf(':', i); int a = j.indexOf('"', i + 1); int b = j.indexOf('"', a + 1);
  return (a < 0 || b < 0) ? "" : j.substring(a + 1, b);
}
static long numero(const String& j, const char* k, long def) {
  int i = j.indexOf(String("\"") + k + "\"");  if (i < 0) return def;
  i = j.indexOf(':', i); if (i < 0) return def;
  return j.substring(i + 1).toInt();
}

bool corazonOrden(const String& j) {
  String m = texto(j, "m"); m.toLowerCase();
  EstiloCorazon e = finEfecto ? efecto : fondo;
  if      (m == "apagado")  e.modo = C_APAGADO;
  else if (m == "fijo")     e.modo = C_FIJO;
  else if (m == "latido")   e.modo = C_LATIDO;
  else if (m == "respira")  e.modo = C_RESPIRA;
  else if (m == "arcoiris") e.modo = C_ARCOIRIS;
  else if (m != "")         return false;
  String c = texto(j, "c");
  if (c.length() == 6) e.color = strtoul(c.c_str(), nullptr, 16);
  e.bpm    = constrain(numero(j, "bpm", e.bpm), 20, 180);
  e.brillo = constrain(numero(j, "b", e.brillo), 0, 100);
  long s = numero(j, "s", 0);
  if (s > 0) corazonTemporal(e, constrain(s, 1, 600) * 1000UL);
  else       corazonFijar(e);
  return true;
}

// Algunos gestos traen su propio efecto (aunque la cabeza no diga nada).
void corazonAlGesto(const char* g) {
  if (!strcmp(g, "te_extrano"))   corazonTemporal({C_LATIDO, 0xFF0030, 140, 100}, 10000);
  else if (!strcmp(g, "celebrar")) corazonTemporal({C_ARCOIRIS, 0, 0, 100}, 4000);
  else if (!strcmp(g, "mensaje"))  corazonTemporal({C_LATIDO, 0xFF60A0, 110, 90}, 6000);
  else if (!strcmp(g, "mareada"))  corazonTemporal({C_LATIDO, 0xFFA000, 150, 70}, 3000);
}
