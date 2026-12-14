// protocolo.h – mensajes con la cabeza (UART D6/D7) y con el PC (USB)
//   Hacia la cabeza (una línea JSON por mensaje, doc parte B §7):
//     {"event":"TOUCH","where":"cabeza"}      evento de sensor
//     {"emotion":"happy"}                     cara que debe poner
//     {"status":"ok","action":"feliz","completed":true}   ACK / terminado
//     {"hb":12,"state":"REPOSO"}              latido cada 500 ms
//   Desde la cabeza (o el Monitor Serie):
//     happy        |  {"cmd":"emotion","name":"happy"}
//     saludo       |  {"cmd":"gesture","action":"wave","speed":50}
//     {"hb":1}     (latido de la cabeza)
#pragma once
#include <Arduino.h>

void iniciarProtocolo();
void atenderProtocolo(unsigned long ahora);
void enviarEvento(const char* evento, const char* detalle);
void enviarEmocion(const char* emocion);
void enviarAck(const char* accion, bool terminado);
void enviarError(const char* accion, const char* msg);
extern bool modoDiag;
