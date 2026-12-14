// corazon.h – LED del corazón en el pecho (WS2812B en D2) [Propuesta doc A14]
//   Modos:  apagado | fijo | latido (pum-pum) | respira (lento, de noche) | arcoiris (fiesta)
//   La cabeza lo maneja con {"cmd":"corazon","m":"latido","c":"ff3060","bpm":70,"b":60,"s":0}
//     c   = color en hexadecimal RRGGBB      bpm = latidos por minuto (20..180)
//     b   = brillo 0..100 (se escala al tope CORAZON_BRILLO_MAX de config.h)
//     s   = segundos: >0 es un efecto temporal y después vuelve al anterior
//   Sin el LED conectado no pasa nada (la salida queda sin carga).
#pragma once
#include <Arduino.h>

enum ModoCorazon { C_APAGADO, C_FIJO, C_LATIDO, C_RESPIRA, C_ARCOIRIS };

struct EstiloCorazon {
  ModoCorazon modo; uint32_t color; uint8_t bpm; uint8_t brillo;   // brillo 0..100
};

void iniciarCorazon();
void actualizarCorazon(unsigned long ahora);           // llamar cada ~20 ms
void corazonFijar(const EstiloCorazon& e);             // estilo de fondo
void corazonTemporal(const EstiloCorazon& e, unsigned long ms);  // efecto y vuelve
bool corazonOrden(const String& json);                 // {"cmd":"corazon",...}
void corazonAlGesto(const char* gesto);                // efectos de algunos gestos
const char* nombreModoCorazon();
