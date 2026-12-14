// =====================================================================
//  pantalla_juli.h  –  La pantalla redonda de Juli, por capas
//
//    Capa 1 (fondo):   los ojos de Juli (ojos_juli.cc). Siempre que no
//                      haya otra cosa, se ve la cara.
//    Capa 2 (tarjeta): algo que mostrar un rato: texto, número grande,
//                      icono, imagen o temporizador. Tapa la cara y, al
//                      terminar su tiempo, vuelve sola a la cara.
//    Capa 3 (arriba):  lo de Xiaozhi: barra de estado, avisos y subtítulos
//                      (lo que Juli dice), siempre visibles.
//
//  Las tarjetas se pueden pedir desde:
//    - la IA (herramientas MCP self.screen.*),
//    - las apps por MQTT o HTTP: {"cmd":"pantalla","tipo":"numero",...},
//    - los eventos del cuerpo (tabla en enlace_cuerpo.cc).
// =====================================================================
#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "display/lcd_display.h"
#include "ojos_juli.h"

class LvglAllocatedImage;

class PantallaJuli : public SpiLcdDisplay {
public:
    // Qué mostrar en una tarjeta. Los campos vacíos no se muestran.
    struct Tarjeta {
        std::string tipo;     // texto | numero | icono | imagen | temporizador
        std::string titulo;   // texto chico arriba
        std::string texto;    // texto normal (o el pie, debajo del número/icono)
        std::string valor;    // número grande: "3", "12:30", "-5", "2-1"
        std::string icono;    // nombre de icono: star, favorite, alarm, music_note...
        std::string url;      // imagen JPG por http(s)
        int segundos = 8;     // cuánto dura (0 = hasta que la quiten). En
                              // "temporizador" es la cuenta regresiva.
        bool sonido = true;   // temporizador: sonar al terminar (el pomodoro
                              // pone false porque usa su propia campanita)
    };

    PantallaJuli(esp_lcd_panel_io_handle_t io, esp_lcd_panel_handle_t panel, int width,
                 int height, int offset_x, int offset_y, bool mirror_x, bool mirror_y,
                 bool swap_xy);

    static PantallaJuli* Instancia() { return instancia_; }

    virtual void SetupUI() override;
    virtual bool SetEmotion(const char* emotion) override;
    // Subtítulos: oculta los avisos internos "[aviso] ..." y cuenta la charla
    // de Julieta como interacción (para el ánimo y el saludo del día).
    virtual void SetChatMessage(const char* role, const char* content) override;

    // Cara de reposo según el ánimo (la pone juli_vida.cc).
    void PonerCaraReposo(const char* emocion);
    // ¿Hay una tarjeta tapando la cara?
    bool HayTarjeta();

    // Devuelve "" si salió bien, o el motivo del error. Se puede llamar
    // desde cualquier tarea.
    std::string MostrarTarjeta(const Tarjeta& t);
    void VolverALaCara();

    // Para las órdenes de MQTT/HTTP: {"cmd":"pantalla","tipo":...}
    std::string AplicarOrdenJson(const std::string& json);

    // Giro de la cabeza (si el cuerpo lo informa): los ojos lo siguen.
    void PonerYaw(float grados);

    // Herramientas MCP para la IA (self.screen.*)
    void RegistrarHerramientasMcp();

private:
    static void RedondearArea(lv_event_t* e);
    static void AlDibujarDigitos(lv_event_t* e);
    static void AlFinTarjeta(lv_timer_t* t);
    static void AlTickTemporizador(lv_timer_t* t);
    static void TareaDescarga(void* arg);

    void CrearCapaTarjeta();
    void LimpiarTarjeta();             // con la pantalla bloqueada
    void ProgramarFin(int segundos);   // con la pantalla bloqueada
    void PonerValorGrande(const std::string& valor);
    void ActualizarTemporizador();

    static PantallaJuli* instancia_;

    OjosJuli ojos_;
    std::string emocion_pedida_ = "neutral";

    // Capa de tarjetas
    lv_obj_t* tarjeta_ = nullptr;
    lv_obj_t* lbl_titulo_ = nullptr;
    lv_obj_t* lbl_texto_ = nullptr;
    lv_obj_t* lbl_icono_ = nullptr;
    lv_obj_t* lbl_valor_ = nullptr;    // número con letra normal agrandada (respaldo)
    lv_obj_t* digitos_ = nullptr;      // número grande dibujado (estilo reloj)
    lv_obj_t* img_ = nullptr;
    std::string valor_digitos_;
    lv_timer_t* timer_fin_ = nullptr;
    lv_timer_t* timer_cuenta_ = nullptr;
    int64_t fin_cuenta_ms_ = 0;
    bool sonido_cuenta_ = true;
    std::unique_ptr<LvglAllocatedImage> imagen_;
    std::atomic<bool> descargando_{false};
    std::string url_pendiente_;
    int segundos_imagen_ = 8;
};
