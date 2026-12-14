// =====================================================================
//  enlace_cuerpo.h  –  La cabeza (Xiaozhi) habla con el cuerpo (XIAO)
//
//  Piénsalo como un módulo de comunicación de un PLC:
//    - una tarea lee la UART línea por línea (como un "scan" de entradas),
//    - un temporizador manda el latido cada 500 ms,
//    - un watchdog avisa si el cuerpo deja de responder.
//
//  Protocolo: PROTOCOLO.md del cuerpo (v1). Una línea JSON por mensaje.
//    Cabeza -> cuerpo:  {"cmd":"emotion","name":"happy"}
//                       {"cmd":"gesture","action":"saludo","speed":50}
//                       {"hb":N}
//    Cuerpo -> cabeza:  {"event":"TOUCH","where":"cabeza"}
//                       {"emotion":"relaxed"}
//                       {"status":"ok","action":"feliz","completed":true}
//                       {"hb":N,"state":"REPOSO"}
// =====================================================================
#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>

#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

class EnlaceCuerpo {
public:
    static EnlaceCuerpo& GetInstance() {
        static EnlaceCuerpo instancia;
        return instancia;
    }

    // Arranca la UART, la tarea de lectura y el latido. Llamar una vez.
    void Iniciar();

    // Registra las herramientas MCP que la IA puede usar (gestos del cuerpo).
    void RegistrarHerramientasMcp();

    // La pantalla avisa aquí cada vez que cambia de cara.
    // Decide si hay que mandársela al cuerpo (sin hacer eco ni repetir).
    void AlCambiarEmocion(const char* emocion);

    // Pide un gesto por nombre (saludo, baile...). Devuelve false si el
    // nombre no está en la lista que el cuerpo entiende.
    bool PedirGesto(const std::string& gesto);

    bool CuerpoConectado() const { return conectado_.load(); }

    // Manda una línea JSON tal cual (la usa juli_vida.cc: modo, corazón).
    void EnviarJson(const std::string& linea) { EnviarLinea(linea); }

    // ---- Para la nube (juli_nube.cc): panel de robots y ajedrez ----
    // Foto del estado actual, para publicarla en MQTT.
    struct Estado {
        std::string state;    // REPOSO / EN_GESTO / VOLVIENDO (lo dice el cuerpo)
        std::string gesture;  // gesto en curso ("" si ninguno)
        std::string emotion;  // cara que está en la pantalla
        bool cuerpo;          // ¿el cuerpo responde?
    };
    Estado LeerEstado();

    // Aplica una orden que llega de afuera (MQTT "orden" o POST /juli):
    //   {"cmd":"gesture","action":"saludo"}
    //   {"cmd":"emotion","name":"happy","say":"¡Ñam!","event":"capture"}
    //   {"cmd":"anim","name":"x","emotion":"happy","pasos":[[0,10,90,90,500,0],...]}
    //   {"cmd":"pantalla","tipo":"numero","valor":"2-1","titulo":"Ajedrez"}
    // Devuelve "" si salió bien, o el motivo del error.
    std::string AplicarOrden(const std::string& json);

    // Avisos hacia la nube (los pone juli_nube.cc).
    void AlEventoDelCuerpo(std::function<void(const std::string&)> fn) { al_evento_ = std::move(fn); }
    void AlCambiarEstado(std::function<void()> fn) { al_cambiar_estado_ = std::move(fn); }

    // La placa pone aquí qué hacer para "despertar" la pantalla cuando
    // llega un evento del cuerpo (salir del ahorro de energía).
    void AlDespertar(std::function<void()> fn) { despertar_ = std::move(fn); }

private:
    EnlaceCuerpo() = default;

    void EnviarLinea(const std::string& linea);
    void TareaLectura();
    void ProcesarLinea(const std::string& linea);
    void AlRecibirEvento(const std::string& evento, const std::string& donde);
    void AlRecibirEmocion(const std::string& emocion);
    void Latido();

    bool iniciado_ = false;
    std::function<void()> despertar_;
    std::function<void(const std::string&)> al_evento_;
    std::function<void()> al_cambiar_estado_;
    void AvisarCambioEstado() { if (al_cambiar_estado_) al_cambiar_estado_(); }
    void EnviarEmocionDirecta(const std::string& emocion);
    esp_timer_handle_t temporizador_latido_ = nullptr;
    uint32_t contador_latido_ = 0;

    // Watchdog del cuerpo
    std::atomic<int64_t> t_ultimo_mensaje_us_{0};  // última línea válida del cuerpo
    std::atomic<bool> visto_alguna_vez_{false};
    std::atomic<bool> conectado_{false};

    // Último estado conocido (para la herramienta get_status)
    std::mutex mutex_estado_;
    std::string estado_cuerpo_ = "desconocido";
    std::string ultimo_evento_;
    int64_t t_ultimo_evento_us_ = 0;
    std::string ultimo_ack_;
    std::string gesto_actual_;      // del ACK del cuerpo
    std::string emocion_actual_;    // última cara puesta en pantalla

    // Anti-eco: la última cara que puso el CUERPO no se le devuelve.
    std::string emocion_del_cuerpo_;
    int64_t t_emocion_del_cuerpo_us_ = 0;
    // Anti-repetición: no mandar la misma emoción varias veces seguidas.
    std::string ultima_emocion_enviada_;
    int64_t t_ultima_emocion_enviada_us_ = 0;
};
