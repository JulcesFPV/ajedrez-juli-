// gestos.cpp – RECETAS (como pasos de un GRAFCET) + MÁQUINA DE ESTADOS
//   REPOSO --(pedido)--> EN_GESTO --(termina)--> VOLVIENDO --> REPOSO
#include "gestos.h"
#include "config.h"
#include "protocolo.h"
#include "modo.h"
#include "corazon.h"

// Cada Paso = { yaw, pitch, brazoIzq, brazoDer, ms para llegar, vibración }
// M = "mantener": ese servo no se mueve en este paso.
struct Paso  { int16_t a[NUM_SERVOS]; uint16_t ms; uint8_t vib; };

// emocion = nombre de emoción de Xiaozhi que la cabeza debe mostrar
// cuando el gesto lo inicia el cuerpo (un sensor o el USB).
struct Gesto { const char* nombre; const char* emocion; const Paso* pasos; uint8_t n; };
#define GESTO(nombre, emocion, tabla) { nombre, emocion, tabla, sizeof(tabla) / sizeof(Paso) }

const int16_t M = 999;


//                       yaw pitch izq der   ms  vib
const Paso P_REPOSO[] = {{  0,   0,  15, 15, 700, 0}};

const Paso P_FELIZ[] = {
  {  0,  10,  90,  90, 400, 0},     // brazos arriba, mira arriba
  {  0,  15, 110, 110, 200, 0},     // rebote
  {  0,  10,  80,  80, 200, 0},
  {  0,  15, 110, 110, 200, 0},
  {  0,  10,  80,  80, 200, 0},
  {  0,  10,  90,  90, 300, 0},
};

const Paso P_TRISTE[] = {
  {  0, -20,   5,   5, 1200, 0},    // cabeza abajo, brazos caídos (lento)
  { 10, -25,   5,   5,  900, 0},    // mira de lado
  {-10, -25,   5,   5, 1200, 0},
  {  0, -20,   5,   5, 1500, 0},    // se queda pensativa
};

const Paso P_SORPRESA[] = {
  {  0,  20, 100, 100, 150, 1},     // ¡salto! rápido + vibración
  {  0,  20, 100, 100, 800, 0},     // se queda congelada
  {  0,   5,  40,  40, 700, 0},     // se calma
};

const Paso P_SALUDO[] = {
  { 15,   5,  15, 110, 400, 0},     // levanta brazo derecho
  { 15,   5,  15,  80, 250, 0},     // mueve la mano
  { 15,   5,  15, 110, 250, 0},
  { 15,   5,  15,  80, 250, 0},
  { 15,   5,  15, 110, 250, 0},
};

const Paso P_BAILE[] = {
  {-30,   5, 110,  20, 350, 0},
  { 30,   5,  20, 110, 350, 0},
  {-30,  -5, 110,  20, 350, 0},
  { 30,  -5,  20, 110, 350, 0},
  {  0,  15, 110, 110, 300, 0},
  {  0, -10,  30,  30, 300, 0},
  {  0,  15, 110, 110, 300, 0},
};

const Paso P_CARICIA[] = {          // TOUCH cabeza: "Mmm, qué rico"
  { 20, -10,   M,   M, 800, 0},     // inclina la cabeza despacio
  { 25, -12,   M,   M, 1200, 0},    // se queda disfrutando
};

const Paso P_CHOCALA[] = {          // TOUCH brazo: "¡Chócala!"
  {  0,  10,   M, 120, 300, 0},     // levanta ese brazo
  {  M,   M,   M, 120, 1200, 0},    // espera el choque
};

const Paso P_CHOCALA_IZQ[] = {      // TOUCH brazo izquierdo
  {  0,  10, 120,   M, 300, 0},
  {  M,   M, 120,   M, 1200, 0},
};

const Paso P_MANO[] = {             // PRESSURE: "¡Me estás dando la mano!"
  {  0,  10,   M,  60, 300, 1},     // vibración corta
  {  0,  10,   M,  60, 300, 0},
};

const Paso P_TIMIDA[] = {           // PROXIMITY: tímida, luego sonríe
  {-25, -15,  30,  30, 250, 0},     // se esconde un poco
  {-25, -15,  30,  30, 600, 0},
  {  0,  20,  15,  15, 600, 0},     // mira arriba
  {  0,  15,  15,  90, 400, 0},     // saludito
  {  0,  15,  15,  60, 250, 0},
  {  0,  15,  15,  90, 250, 0},
};

const Paso P_VOLANDO[] = {          // LIFTED: "¡Estoy volando!"
  {  0,  15, 120, 120, 300, 1},
  {  0,  15, 100, 120, 250, 0},
  {  0,  15, 120, 100, 250, 0},
  {  0,  15, 100, 120, 250, 0},
  {  0,  15, 120, 120, 250, 0},
};

const Paso P_MAREADA[] = {          // SHAKE: "¡Ay, me estás moviendo!"
  {-10,   8,  40,  20, 120, 1},
  { 10,  -8,  20,  40, 120, 0},
  {-10,   8,  40,  20, 120, 1},
  { 10,  -8,  20,  40, 120, 0},
  {  0,   0,  30,  30, 500, 0},
};

const Paso P_ABURRIDA[] = {         // 1 min sin interacción
  { 40,   0,   M,   M, 1500, 0},    // mira a un lado
  { 40,   0,   M,   M, 800, 0},
  {-40,   0,   M,   M, 2500, 0},    // mira al otro
  {-40,   0,   M,   M, 800, 0},
  {  0,  -5,  10,  10, 1200, 0},
};

const Paso P_ENOJADA[] = {         // angry: brazos cruzados/abajo, "no" con la cabeza
  {  0,  -5,  50,  50, 300, 0},
  {-20,  -5,  50,  50, 200, 0},
  { 20,  -5,  50,  50, 250, 0},
  {-20,  -5,  50,  50, 250, 0},
  {  0, -10,  50,  50, 600, 0},
};

const Paso P_PENSANDO[] = {         // thinking: mira arriba de lado, "mano en el mentón"
  { 20,  15,   M,  70, 700, 0},
  { 20,  15,   M,  70, 1500, 0},
};

const Paso P_DORMIDA[] = {          // sleepy: cabeza cae despacio, cabeceo
  {  0, -20,   5,   5, 1500, 0},
  {  0, -10,   5,   5, 700, 0},
  {  0, -25,   5,   5, 1500, 0},
};

const Paso P_CONFUNDIDA[] = {       // confused: ladea la cabeza a un lado y al otro
  { 25,   5,  30,  50, 500, 0},
  {-25,   5,  50,  30, 700, 0},
  {  0,   0,  30,  30, 500, 0},
};

const Paso P_CARINO[] = {           // loving / kissy: brazos al frente, "abrazo"
  {  0,  10,  70,  70, 600, 0},
  { 10,  10,  80,  80, 600, 0},
  {-10,  10,  80,  80, 600, 0},
};

const Paso P_ORGULLOSA[] = {        // confident / cool: pecho afuera, mira arriba
  {  0,  20,  40,  40, 500, 0},
  {  0,  20,  40,  40, 1000, 0},
};

const Paso P_GUINO[] = {            // winking: gesto rápido con un brazo y la cabeza
  { 10,   5,  15,  70, 250, 0},
  { 10,   5,  15,  70, 500, 0},
};

// ---------- Gestos de la "vida" de Juli (doc A14) ----------
const Paso P_REPOSO_NOCHE[] = {{  0, -20,   5,   5, 1500, 0}};   // postura de dormir

const Paso P_BOSTEZO[] = {          // estira los brazos, cabeza atrás, y se desinfla
  {  0,  20,  60,  60, 1200, 0},
  {  0,  25,  75,  75, 1500, 0},
  {  0,  -5,  20,  20, 1000, 0},
};

const Paso P_DESPERTAR[] = {        // buenos días: se despereza
  {  0, -15,  10,  10,  300, 0},
  {  0,  20, 120, 120, 1500, 0},
  {  0,  20, 110, 110,  600, 0},
  {  0,   5,  30,  30,  800, 0},
};

const Paso P_SUENO[] = {            // la tocan de noche: se acomoda y sigue durmiendo
  {  5, -12,   5,   5,  600, 0},
  { -5, -14,   5,   5,  600, 0},
  {  0, -20,   5,   5, 1200, 0},
};

const Paso P_CELEBRAR[] = {         // terminó un pomodoro o una tarea
  {  0,  15, 120, 120,  300, 1},
  {-25,  15,  60, 120,  250, 0},
  { 25,  15, 120,  60,  250, 0},
  {-25,  15,  60, 120,  250, 0},
  { 25,  15, 120,  60,  250, 0},
  {  0,  20, 120, 120,  300, 1},
  {  0,  20, 110, 110,  500, 0},
};

const Paso P_TE_EXTRANO[] = {       // llegó un "te extraño": abrazo con latido en la vibración
  {  0,  10,  80,  80,  800, 1},
  {  0,  10,  80,  80,  150, 0},
  {  0,  10,  85,  85,  150, 1},
  {  0,  10,  85,  85, 1200, 0},
  { 10,  10,  80,  80,  800, 0},
  {-10,  10,  80,  80,  800, 0},
};

const Paso P_MENSAJE[] = {          // llegó un mensaje de papá: saluda y baila un poquito
  { 15,  10,  15, 110,  400, 1},
  { 15,  10,  15,  80,  250, 0},
  { 15,  10,  15, 110,  250, 0},
  {-25,  10, 110,  20,  350, 0},
  { 25,  10,  20, 110,  350, 0},
  {  0,  15, 100, 100,  400, 0},
};

const Paso P_ANIMO[] = {            // pomodoro a la mitad: "¡vas súper bien!"
  {  0,  10,   M,  90,  300, 0},
  {  0,  -5,   M,  90,  250, 0},
  {  0,  10,   M,  90,  250, 0},
  {  0,   0,   M,  90,  500, 0},
};

const Gesto GESTOS[] = {
  GESTO("reposo",      "neutral",   P_REPOSO),
  GESTO("feliz",       "happy",     P_FELIZ),
  GESTO("triste",      "sad",       P_TRISTE),
  GESTO("sorpresa",    "surprised", P_SORPRESA),
  GESTO("saludo",      "happy",     P_SALUDO),
  GESTO("baile",       "laughing",  P_BAILE),
  GESTO("caricia",     "relaxed",   P_CARICIA),
  GESTO("chocala",     "surprised", P_CHOCALA),
  GESTO("chocala_izq", "surprised", P_CHOCALA_IZQ),
  GESTO("mano",        "loving",    P_MANO),
  GESTO("timida",      "embarrassed", P_TIMIDA),
  GESTO("volando",     "shocked",   P_VOLANDO),
  GESTO("mareada",     "silly",     P_MAREADA),
  GESTO("aburrida",    "sleepy",    P_ABURRIDA),
  GESTO("enojada",     "angry",     P_ENOJADA),
  GESTO("pensando",    "thinking",  P_PENSANDO),
  GESTO("dormida",     "sleepy",    P_DORMIDA),
  GESTO("confundida",  "confused",  P_CONFUNDIDA),
  GESTO("carino",      "loving",    P_CARINO),
  GESTO("orgullosa",   "confident", P_ORGULLOSA),
  GESTO("guino",       "winking",   P_GUINO),
  GESTO("reposo_noche","sleepy",    P_REPOSO_NOCHE),
  GESTO("bostezo",     "sleepy",    P_BOSTEZO),
  GESTO("despertar",   "happy",     P_DESPERTAR),
  GESTO("sueno",       "sleepy",    P_SUENO),
  GESTO("celebrar",    "laughing",  P_CELEBRAR),
  GESTO("te_extrano",  "loving",    P_TE_EXTRANO),
  GESTO("mensaje",     "happy",     P_MENSAJE),
  GESTO("animo",       "confident", P_ANIMO),
};
const int NUM_GESTOS = sizeof(GESTOS) / sizeof(Gesto);

// Tabla de equivalencias "nombre que llega" -> gesto.
struct Alias { const char* entrada; const char* gesto; };
const Alias ALIAS[] = {
  // Eventos de sensores (doc A12)
  {"touch_cabeza", "caricia"},  {"touch_brazo", "chocala"},
  {"touch_brazo_izq", "chocala_izq"}, {"touch_espalda", "carino"},
  {"touch_barriga", "baile"},   {"pressure", "mano"},
  {"proximity", "timida"},      {"lifted", "volando"},
  {"shake", "mareada"},         {"placed", "feliz"},
  {"fall", "triste"},          {"righted", "feliz"},
  {"parar", "reposo"},          {"stop", "reposo"},
  // Las 21 emociones de Xiaozhi (cara en pantalla -> gesto)
  {"neutral", "reposo"},  {"happy", "feliz"},      {"laughing", "baile"},
  {"funny", "feliz"},     {"sad", "triste"},       {"crying", "triste"},
  {"angry", "enojada"},   {"loving", "carino"},    {"kissy", "carino"},
  {"embarrassed", "timida"}, {"surprised", "sorpresa"}, {"shocked", "sorpresa"},
  {"thinking", "pensando"},  {"winking", "guino"},  {"cool", "orgullosa"},
  {"confident", "orgullosa"}, {"relaxed", "reposo"}, {"delicious", "feliz"},
  {"sleepy", "dormida"},  {"silly", "mareada"},    {"confused", "confundida"},
  // Acciones en inglés del ejemplo del doc ({"cmd":"gesture","action":"wave"})
  {"wave", "saludo"},     {"dance", "baile"},
  {"yawn", "bostezo"},    {"celebrate", "celebrar"}, {"miss_you", "te_extrano"},
};

// ---------------- Máquina de estados ----------------
static const char* NOMBRE_ESTADO[] = {"REPOSO", "EN_GESTO", "VOLVIENDO"};
static Estado        estado = REPOSO;
static const Gesto*  gesto  = nullptr;
static int           paso   = 0;
static unsigned long tInicioPaso = 0;
static float         desde[NUM_SERVOS];
static unsigned long tUltimaOrden = 0;
static int           prioridadActual = P_NINGUNA;

Estado estadoActual() { return estado; }
const char* nombreEstado() { return NOMBRE_ESTADO[estado]; }

static void cambiarEstado(Estado nuevo) {
  if (nuevo != estado) {
    Serial.printf("[estado] %s -> %s\n", NOMBRE_ESTADO[estado], NOMBRE_ESTADO[nuevo]);
    estado = nuevo;
  }
}

static void empezarPaso(int i) {
  paso = i;
  tInicioPaso = millis();
  for (int s = 0; s < NUM_SERVOS; s++) desde[s] = servo[s].angulo();
  digitalWrite(PIN_VIBRA, gesto->pasos[paso].vib ? HIGH : LOW);
}

static void lanzar(const Gesto* g, Estado e) {
  gesto = g;
  cambiarEstado(e);
  empezarPaso(0);
}

static const Gesto* buscar(const String& nombre);

// De noche "reposo" es la postura de dormir.
static const Gesto* gestoReposo() {
  static const Gesto* noche = buscar("reposo_noche");
  return modoActual() == M_NOCHE ? noche : &GESTOS[0];
}
static bool esReposo(const Gesto* g) { return g == &GESTOS[0] || g == buscar("reposo_noche"); }

static const Gesto* buscar(const String& nombre) {
  for (int i = 0; i < NUM_GESTOS; i++)
    if (nombre == GESTOS[i].nombre) return &GESTOS[i];
  return nullptr;
}

void iniciarGestos() {
  pinMode(PIN_VIBRA, OUTPUT);
  digitalWrite(PIN_VIBRA, LOW);
  iniciarServos();
  for (int s = 0; s < NUM_SERVOS; s++) servo[s].escribir(P_REPOSO[0].a[s]);
  tUltimaOrden = millis();
}

bool pedirGesto(String nombre, int prioridad, Origen origen) {
  nombre.trim();
  nombre.toLowerCase();
  for (const Alias& a : ALIAS)
    if (nombre == a.entrada) { nombre = a.gesto; break; }

  const Gesto* g = buscar(nombre);
  if (!g) { enviarError(nombre.c_str(), "desconocido"); return false; }
  if (esReposo(g)) g = gestoReposo();

  if (estado == EN_GESTO && prioridad <= prioridadActual && !esReposo(g)) {
    Serial.printf("  (ignorado '%s': ocupada con algo igual o más importante)\n", g->nombre);
    return false;
  }

  tUltimaOrden = millis();
  bool reposo = esReposo(g);
  prioridadActual = reposo ? P_NINGUNA : prioridad;
  enviarAck(g->nombre, false);
  if (origen != DESDE_CABEZA) enviarEmocion(g->emocion);   // la cabeza pone la cara
  corazonAlGesto(g->nombre);
  lanzar(g, reposo ? VOLVIENDO : EN_GESTO);
  return true;
}

void actualizarMovimiento() {
  if (estado == REPOSO) return;
  const Paso& p = gesto->pasos[paso];
  float t = p.ms ? (float)(millis() - tInicioPaso) / p.ms : 1.0f;
  if (t > 1.0f) t = 1.0f;
  float suave = t * t * (3.0f - 2.0f * t);        // rampa en S

  for (int s = 0; s < NUM_SERVOS; s++) {
    if (p.a[s] == M) continue;
    servo[s].escribir(desde[s] + (p.a[s] - desde[s]) * suave);
  }
  if (t < 1.0f) return;

  if (paso + 1 < gesto->n) {
    empezarPaso(paso + 1);
  } else if (estado == EN_GESTO) {
    enviarAck(gesto->nombre, true);
    prioridadActual = P_NINGUNA;
    lanzar(gestoReposo(), VOLVIENDO);
  } else {
    digitalWrite(PIN_VIBRA, LOW);
    cambiarEstado(REPOSO);
  }
}

void revisarAburrimiento(unsigned long ahora) {
  unsigned long limite = tiempoAburrimiento();          // depende del modo (0 = nunca)
  if (limite == 0) { tUltimaOrden = ahora; return; }
  if (estado == REPOSO && ahora - tUltimaOrden >= limite) {
    Serial.println(F("[auto] aburrida"));
    pedirGesto("aburrida", P_NINGUNA, DESDE_SENSOR);
  }
}

void listarGestos(Print& out) {
  out.print(F("Gestos:"));
  for (int i = 0; i < NUM_GESTOS; i++) { out.print(' '); out.print(GESTOS[i].nombre); }
  out.println();
  out.println(F("Eventos: touch_cabeza touch_espalda touch_barriga touch_brazo touch_brazo_izq"));
  out.println(F("         pressure proximity lifted placed shake fall righted"));
  out.println(F("Emociones Xiaozhi: happy sad angry surprised thinking sleepy ... (21)"));
  out.println(F("Modos: modo mascota | modo estudio | modo foco | modo noche"));
  out.println(F("Corazón: {\"cmd\":\"corazon\",\"m\":\"latido\",\"c\":\"ff3060\",\"bpm\":70,\"b\":60}"));
  out.println(F("Otros: parar, ayuda, diag (muestra lecturas de sensores)"));
}
