// sensores.h – touch (MCP23017 + TTP223), FSR, ToF frontal/inferior, MPU6050
#pragma once
#include <Arduino.h>
void iniciarSensores();
void leerSensores(unsigned long ahora);   // llamar cada CICLO_SENSORES_MS
