#include "protocolo.h"
#include "config.h"
#include "gestos.h"
#include "modo.h"
#include "corazon.h"

#define UART_CABEZA Serial1

bool modoDiag = false;
static bool cabezaVista = false;           // ¿alguna vez habló la cabeza?
static bool cabezaPerdida = false;
static unsigned long tCabeza = 0;          // último mensaje de la cabeza
static uint32_t latido = 0;

// Manda la línea a la cabeza y la muestra también en el Monitor Serie.
static void enviarLinea(const String& s) {
  UART_CABEZA.println(s);
  Serial.print(F("-> ")); Serial.println(s);
}

void enviarEvento(const char* evento, const char* detalle) {
  enviarLinea(String("{\"event\":\"") + evento + "\",\"where\":\"" + detalle + "\"}");
}
void enviarEmocion(const char* emocion) {
  enviarLinea(String("{\"emotion\":\"") + emocion + "\"}");
}
void enviarAck(const char* accion, bool terminado) {
  enviarLinea(String("{\"status\":\"ok\",\"action\":\"") + accion +
              "\",\"completed\":" + (terminado ? "true" : "false") + "}");
}
void enviarError(const char* accion, const char* msg) {
  enviarLinea(String("{\"status\":\"error\",\"action\":\"") + accion + "\",\"msg\":\"" + msg + "\"}");
}

// Saca el valor de "clave":"valor" de un JSON simple (sin librerías).
static String valorJson(const String& j, const char* clave) {
  String k = String("\"") + clave + "\"";
  int i = j.indexOf(k);
  if (i < 0) return "";
  i = j.indexOf(':', i + k.length());
  if (i < 0) return "";
  int a = j.indexOf('"', i + 1);
  if (a < 0) return "";
  int b = j.indexOf('"', a + 1);
  if (b < 0) return "";
  return j.substring(a + 1, b);
}

static void procesarLinea(String linea, Origen origen) {
  linea.trim();
  if (linea.length() == 0) return;
  if (origen == DESDE_CABEZA) { tCabeza = millis(); cabezaVista = true;
    if (cabezaPerdida) { cabezaPerdida = false; Serial.println(F("[uart] cabeza de vuelta")); } }

  String orden = linea;
  if (linea.startsWith("{")) {                       // formato JSON
    if (linea.indexOf("\"hb\"") >= 0) return;        // solo latido
    String cmd = valorJson(linea, "cmd");
    if (cmd == "modo") {                             // {"cmd":"modo","v":"noche"}
      if (modoOrden(linea)) enviarAck("modo", true); else enviarError("modo", "desconocido");
      return;
    }
    if (cmd == "corazon") {                          // {"cmd":"corazon","m":"latido",...}
      if (corazonOrden(linea)) enviarAck("corazon", true); else enviarError("corazon", "desconocido");
      return;
    }
    orden = valorJson(linea, "name");
    if (orden == "") orden = valorJson(linea, "action");
    if (orden == "") orden = valorJson(linea, "emotion");
    if (orden == "") { enviarError("?", "json sin name/action/emotion"); return; }
  }
  String o = orden; o.toLowerCase();
  if (o == "ayuda" || o == "help") { listarGestos(Serial); return; }
  if (o.startsWith("modo ")) {                       // Monitor Serie: "modo noche"
    if (!aplicarModo(o.substring(5))) Serial.println(F("modos: mascota estudio foco noche"));
    return;
  }
  if (o == "diag") { modoDiag = !modoDiag; Serial.printf("diag %s\n", modoDiag ? "ON" : "OFF"); return; }
  pedirGesto(orden, P_ORDEN, origen);
}

// Junta caracteres hasta Enter, sin bloquear. Ignora basura (el XIAO y
// la cabeza pueden mandar mensajes de arranque: doc A4).
static void leerPuerto(Stream& s, String& buf, Origen origen) {
  while (s.available()) {
    char c = s.read();
    if (c == '\n' || c == '\r') { procesarLinea(buf, origen); buf = ""; }
    else if (c >= 32 && c < 127) { if (buf.length() < 120) buf += c; else buf = ""; }
  }
}

void iniciarProtocolo() {
  Serial.begin(BAUD);                                        // USB
  UART_CABEZA.begin(BAUD, SERIAL_8N1, PIN_UART_RX, PIN_UART_TX);
}

void atenderProtocolo(unsigned long ahora) {
  static String bufUsb, bufCabeza;
  leerPuerto(Serial, bufUsb, DESDE_USB);
  leerPuerto(UART_CABEZA, bufCabeza, DESDE_CABEZA);

  static unsigned long tLatido = 0;                // latido hacia la cabeza
  if (ahora - tLatido >= LATIDO_MS) {
    tLatido = ahora;
    UART_CABEZA.printf("{\"hb\":%lu,\"state\":\"%s\",\"modo\":\"%s\"}\n",
                       (unsigned long)++latido, nombreEstado(), nombreModo());
  }

  // Watchdog de comunicación: si la cabeza habló alguna vez y se calla
  // 2 s, el cuerpo vuelve a reposo (estado seguro) y espera.
  if (cabezaVista && !cabezaPerdida && ahora - tCabeza > CABEZA_TIMEOUT_MS) {
    cabezaPerdida = true;
    Serial.println(F("[uart] ¡se perdió la cabeza! -> reposo"));
    pedirGesto("parar", P_ORDEN, DESDE_CABEZA);
  }
}
