// modo.h – cómo se porta el cuerpo según el modo que decide la cabeza (doc A14)
//   mascota : juega, se aburre a los 3 min y busca atención
//   estudio : año escolar fuera del horario de estudio; se aburre a los 10 min
//   foco    : horario de estudio o pomodoro: no se aburre, no hace caso a la
//             proximidad (Julieta está sentada al frente) y no baila
//   noche   : duerme; si la tocan se mueve un poquito y sigue durmiendo
// La cabeza manda {"cmd":"modo","v":"estudio","aburre":600}  (aburre en segundos, 0 = nunca)
#pragma once
#include <Arduino.h>

enum ModoVida { M_MASCOTA, M_ESTUDIO, M_FOCO, M_NOCHE };

void        iniciarModo();
ModoVida    modoActual();
const char* nombreModo();
bool        modoOrden(const String& json);          // {"cmd":"modo",...}
bool        aplicarModo(const String& nombre, long aburreSeg = -1);
unsigned long tiempoAburrimiento();                 // 0 = no se aburre
// Traduce el gesto que pidió un sensor según el modo ("" = no moverse).
String      gestoSegunModo(const String& gesto, const char* evento);
