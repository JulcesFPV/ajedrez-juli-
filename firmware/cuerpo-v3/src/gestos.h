// gestos.h – recetas de movimiento y la máquina de estados que las ejecuta
#pragma once
#include <Arduino.h>
#include "servos.h"

// Prioridad: un pedido solo interrumpe un gesto de prioridad menor.
enum Prioridad { P_NINGUNA = 0, P_PROXIMIDAD = 1, P_TOQUE = 2, P_ALERTA = 3, P_ORDEN = 9 };

// De dónde vino el pedido (para no devolverle la emoción a la cabeza
// si fue ella quien la mandó).
enum Origen { DESDE_USB, DESDE_CABEZA, DESDE_SENSOR };

enum Estado { REPOSO, EN_GESTO, VOLVIENDO };

void   iniciarGestos();
void   actualizarMovimiento();                 // llamar cada CICLO_SERVOS_MS
void   revisarAburrimiento(unsigned long ahora);
bool   pedirGesto(String nombre, int prioridad, Origen origen);
Estado estadoActual();
const char* nombreEstado();
void   listarGestos(Print& p);
