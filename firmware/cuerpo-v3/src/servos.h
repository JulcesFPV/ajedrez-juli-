// servos.h – un servo con el PWM interno (LEDC) y límites de seguridad
#pragma once
#include <Arduino.h>

class ServoJuli {
public:
  void iniciar(int pin, int canal, float minLog, float maxLog, float centroFisico, bool invertido);
  void escribir(float gradosLogicos);   // nunca pasa de los límites
  float angulo() const { return _actual; }
private:
  static const int BITS = 14;
  int _pin = -1, _canal = 0;
  float _min = 0, _max = 0, _centro = 90, _actual = 0;
  bool _inv = false;
};

enum { YAW = 0, PITCH = 1, BIZQ = 2, BDER = 3, NUM_SERVOS = 4 };
extern ServoJuli servo[NUM_SERVOS];
void iniciarServos();
