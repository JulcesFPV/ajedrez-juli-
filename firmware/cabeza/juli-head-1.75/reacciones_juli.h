// =====================================================================
//  reacciones_juli.h  –  Voz y sonidos de las emociones de Juli
//
//  Qué hace (como una tabla de alarmas de un PLC):
//    entrada  = un evento del cuerpo (SHAKE, FALL, LIFTED, TOUCH...) o un
//               cambio de cara (happy, crying...) cuando Juli está callada;
//    salida 1 = un SONIDO corto al tiro (risita, llanto, mareo...), local,
//               sin internet: sonidos_reacciones.h;
//    salida 2 = una CARA (opcional);
//    salida 3 = una FRASE dicha por la IA en vivo: se le manda un
//               "[aviso] ..." con la situación y una idea al azar, y la IA
//               lo dice con sus palabras y con su voz. No hay voz grabada.
//
//  Reglas para que no sea pesada:
//    - La IA habla solo si Juli está en reposo (no la interrumpimos), no
//      está en un pomodoro de foco y pasaron 15 s desde su última reacción
//      hablada. Si no, queda solo el sonido.
//    - Durmiendo solo reacciona a que la sacudan o se caiga.
//    - Sacudirla varias veces seguidas sube el drama: mareada -> se queja
//      -> llora (de mentira) y se ríe al final.
//    - Un mismo sonido de cara no se repite antes de 6 s, y no suena si un
//      evento acaba de sonar (el cuerpo manda la cara justo después).
//
//  Config (tema "config" de la vida, campo "reacciones"):
//    "voz" (por defecto) = sonido + frase de la IA
//    "sonido"            = solo sonidos
//    "no"                = nada
//  y "sonidos": false apaga todos los sonidos de Juli.
// =====================================================================
#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

class ReaccionesJuli {
public:
    static ReaccionesJuli& GetInstance() {
        static ReaccionesJuli instancia;
        return instancia;
    }

    // Arranca la tarea chica que ejecuta lo que va con retardo. Una vez.
    void Iniciar();

    // Herramienta MCP self.juli.sonido (la IA puede reír o llorar con efecto)
    void RegistrarHerramientasMcp();

    // Llega un evento del cuerpo: {"event":"SHAKE","where":"torso"}
    void AlEvento(const std::string& evento, const std::string& donde);

    // Cambió la cara de la pantalla (lo llama EnlaceCuerpo::AlCambiarEmocion)
    void AlCambiarCara(const std::string& emocion);

    // "voz", "sonido" o "no" (lo pone JuliVida al leer la config)
    void PonerNivel(const std::string& nivel);

    // Nombre ("risa", "llanto"...) -> sonido. Vacío si no existe.
    static std::string_view SonidoPorNombre(const std::string& nombre);

private:
    ReaccionesJuli() = default;

    struct Pendiente {
        int64_t t_ms;
        std::function<void()> fn;
    };

    void Tarea();
    void Despues(int ms, std::function<void()> fn);
    void Sonar(std::string_view ogg, int retardo_ms = 0);
    void PonerCara(const std::string& emocion, int retardo_ms);
    void Decir(const std::string& aviso, int retardo_ms);

    std::mutex m_;
    std::vector<Pendiente> pendientes_;
    bool iniciado_ = false;
    std::string nivel_ = "voz";

    // Sacudidas seguidas (para subir el drama)
    int sacudidas_ = 0;
    int64_t t_ultima_sacudida_ms_ = 0;
    int64_t t_caida_ms_ = 0;            // cuándo se cayó (para dar las gracias)

    int64_t t_ultima_voz_ms_ = -100000;
    int64_t t_ultimo_evento_ms_ = -100000;
    int64_t t_sonido_cara_ms_ = -100000;
    std::string ultima_cara_sonada_;
    int voz_id_ = 0;                    // la frase más nueva cancela la anterior
};
