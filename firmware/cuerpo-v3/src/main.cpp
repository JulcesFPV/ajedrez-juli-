/* =====================================================================
   ROBOT JULI – CUERPO (XIAO ESP32S3)  ·  firmware v3
   ---------------------------------------------------------------------
   Archivos (como las secciones de un programa de PLC):
     config.h      parámetros: pines, direcciones, umbrales, tiempos
     servos.*      un servo con PWM y límites de seguridad
     gestos.*      recetas de movimiento + máquina de estados
     sensores.*    touch, presión, ToF, MPU6050 -> eventos
     protocolo.*   mensajes JSON con la cabeza (UART) y el PC (USB)
     corazon.*     LED del pecho que late con el ánimo (v3, doc A14)
     modo.*        mascota / estudio / foco / noche (v3, doc A14)
   Aquí solo está el "scan": nada bloquea, cada tarea tiene su ciclo.
   Los ojos NO están aquí: los dibuja la cabeza. El cuerpo le avisa qué
   emoción poner y qué evento pasó, por la UART (D6/D7).
   ===================================================================== */
#include <Arduino.h>
#include "config.h"
#include "gestos.h"
#include "sensores.h"
#include "protocolo.h"
#include "corazon.h"
#include "modo.h"

void setup() {
  iniciarProtocolo();
  iniciarCorazon();
  iniciarGestos();          // servos a reposo
  delay(1500);              // solo al arrancar: tiempo para abrir el monitor
  Serial.println(F("\n=== Juli cuerpo v3 ==="));
  iniciarSensores();
  iniciarModo();            // empieza en Mascota hasta que la cabeza diga otra cosa
  listarGestos(Serial);
}

void loop() {
  unsigned long ahora = millis();

  atenderProtocolo(ahora);                          // 1. comunicaciones

  static unsigned long tServos = 0;                 // 2. servos cada 20 ms
  if (ahora - tServos >= CICLO_SERVOS_MS) { tServos = ahora; actualizarMovimiento(); }

  static unsigned long tSens = 0;                   // 3. sensores cada 20 ms
  if (ahora - tSens >= CICLO_SENSORES_MS) { tSens = ahora; leerSensores(ahora); }

  revisarAburrimiento(ahora);                       // 4. sin nada un rato -> aburrida (según modo)

  static unsigned long tCorazon = 0;                // 5. corazón cada 20 ms
  if (ahora - tCorazon >= 20) { tCorazon = ahora; actualizarCorazon(ahora); }
}
