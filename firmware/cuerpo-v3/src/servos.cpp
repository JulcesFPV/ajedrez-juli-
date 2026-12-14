#include "servos.h"
#include "config.h"

ServoJuli servo[NUM_SERVOS];

void ServoJuli::iniciar(int pin, int canal, float minLog, float maxLog,
                        float centroFisico, bool invertido) {
  _pin = pin; _canal = canal; _min = minLog; _max = maxLog;
  _centro = centroFisico; _inv = invertido;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(_pin, 50, BITS);
#else
  ledcSetup(_canal, 50, BITS);
  ledcAttachPin(_pin, _canal);
#endif
}

void ServoJuli::escribir(float g) {
  if (g < _min) g = _min;                    // límite de software
  if (g > _max) g = _max;
  _actual = g;
  float fisico = _inv ? _centro - g : _centro + g;
  if (fisico < 0) fisico = 0;
  if (fisico > 180) fisico = 180;
  float us = 500.0f + fisico * (1900.0f / 180.0f);   // 500..2400 µs
  uint32_t duty = (uint32_t)(us * ((1 << BITS) - 1) / 20000.0f);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(_pin, duty);
#else
  ledcWrite(_canal, duty);
#endif
}

/*  Grados LÓGICOS: YAW -60..+60 (0 = frente), PITCH -25..+25 (+ = arriba),
    BRAZOS 0..120 (0 = abajo). Límites iniciales del doc maestro (parte B).
    [CALIBRAR] con el robot armado: "invertido" si gira al revés,
    "centro" si el 0 no queda derecho.                                    */
void iniciarServos() {
  //                   pin            canal  min  max  centro invertido
  servo[YAW  ].iniciar(PIN_YAW,       0,  -60,  60,   90,  false);
  servo[PITCH].iniciar(PIN_PITCH,     1,  -25,  25,   90,  false);
  servo[BIZQ ].iniciar(PIN_BRAZO_IZQ, 2,    0, 120,    0,  false);
  servo[BDER ].iniciar(PIN_BRAZO_DER, 3,    0, 120,    0,  false);
}
