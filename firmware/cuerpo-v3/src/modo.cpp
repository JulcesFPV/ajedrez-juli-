#include "modo.h"
#include "config.h"
#include "corazon.h"
#include "gestos.h"

static ModoVida modo = M_MASCOTA;
static unsigned long aburreMs = ABURRIDA_MS;
static const char* NOMBRES[] = {"mascota", "estudio", "foco", "noche"};

ModoVida modoActual() { return modo; }
const char* nombreModo() { return NOMBRES[modo]; }
unsigned long tiempoAburrimiento() { return aburreMs; }

// Corazón por defecto de cada modo (la cabeza después lo ajusta con el ánimo).
static void corazonDelModo() {
  switch (modo) {
    case M_MASCOTA: corazonFijar({C_LATIDO,  0xFF3060, 60, 60}); break;
    case M_ESTUDIO: corazonFijar({C_LATIDO,  0xFF3060, 60, 40}); break;
    case M_FOCO:    corazonFijar({C_RESPIRA, 0x20FF60, 0,  25}); break;  // verde suave
    case M_NOCHE:   corazonFijar({C_RESPIRA, 0x3050FF, 0,  10}); break;  // azul muy tenue
  }
}

void iniciarModo() { corazonDelModo(); }

bool aplicarModo(const String& nombre, long aburreSeg) {
  String n = nombre; n.toLowerCase();
  ModoVida nuevo;
  if      (n == "mascota") nuevo = M_MASCOTA;
  else if (n == "estudio") nuevo = M_ESTUDIO;
  else if (n == "foco")    nuevo = M_FOCO;
  else if (n == "noche")   nuevo = M_NOCHE;
  else return false;

  ModoVida antes = modo;
  modo = nuevo;
  if (aburreSeg >= 0)          aburreMs = aburreSeg * 1000UL;
  else if (modo == M_MASCOTA)  aburreMs = ABURRIDA_MS;
  else if (modo == M_ESTUDIO)  aburreMs = ABURRIDA_ESTUDIO_MS;
  else                         aburreMs = 0;
  if (modo == M_FOCO || modo == M_NOCHE) aburreMs = 0;   // nunca, aunque digan otra cosa

  Serial.printf("[modo] %s (aburre %lu s)\n", nombreModo(), aburreMs / 1000);
  corazonDelModo();
  // Al cambiar a noche se acuesta; al salir de la noche vuelve a la postura normal.
  if (modo == M_NOCHE && antes != M_NOCHE) pedirGesto("dormida", P_ORDEN, DESDE_CABEZA);
  if (antes == M_NOCHE && modo != M_NOCHE) pedirGesto("parar", P_ORDEN, DESDE_CABEZA);
  return true;
}

static String texto(const String& j, const char* k) {
  int i = j.indexOf(String("\"") + k + "\"");  if (i < 0) return "";
  i = j.indexOf(':', i); int a = j.indexOf('"', i + 1); int b = j.indexOf('"', a + 1);
  return (a < 0 || b < 0) ? "" : j.substring(a + 1, b);
}

bool modoOrden(const String& j) {
  long aburre = -1;
  int i = j.indexOf("\"aburre\"");
  if (i >= 0) { i = j.indexOf(':', i); if (i >= 0) aburre = j.substring(i + 1).toInt(); }
  return aplicarModo(texto(j, "v"), aburre);
}

String gestoSegunModo(const String& gesto, const char* evento) {
  bool alerta = !strcmp(evento, "LIFTED") || !strcmp(evento, "PLACED") || !strcmp(evento, "SHAKE") ||
                !strcmp(evento, "FALL") || !strcmp(evento, "RIGHTED");
  switch (modo) {
    case M_NOCHE:
      if (alerta) return gesto;                 // si la levantan igual reacciona
      return "sueno";                           // se mueve un poquito y sigue durmiendo
    case M_FOCO:
      if (!strcmp(evento, "PROXIMITY")) return "";        // está estudiando al frente
      if (gesto == "touch_barriga") return "touch_espalda"; // cariño en vez de baile
      return gesto;
    default:
      return gesto;
  }
}
