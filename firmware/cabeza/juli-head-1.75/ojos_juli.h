// =====================================================================
//  ojos_juli.h  –  Los ojos de Juli (estilo Eilik) dibujados con LVGL
//
//  Igual que en la simulación de Wokwi (wokwi-ojos/sketch.ino), pero en
//  la pantalla redonda de 466×466:
//    - Cada emoción es una "receta de cara": tamaño del ojo, redondeo,
//      hacia dónde mira y "párpados" negros que lo recortan.
//    - Los valores actuales se acercan suavemente a los de la receta
//      (una rampa), así el cambio se ve animado.
//    - Parpadea cada 2,5–6 s y, cuando está tranquila, mira alrededor.
//    - Si el cuerpo informa el giro de la cabeza (yaw), los ojos lo siguen.
//
//  Rendimiento: solo se redibuja el rectángulo donde están los ojos
//  (no la pantalla entera), 25 veces por segundo como máximo, y nada si
//  no cambió nada.
// =====================================================================
#pragma once

#include <functional>
#include <string>
#include <lvgl.h>

class OjosJuli {
public:
    // Receta de una cara. Unidades: píxeles de la simulación de Wokwi
    // (se multiplican por ESCALA al dibujar en la pantalla real).
    struct Cara {
        float ancho, alto, radio;  // tamaño del ojo y redondeo
        float dx, dy;              // hacia dónde mira (+x derecha, +y abajo)
        float feliz;               // 0..1 recorte de abajo en arco ( ^ ^ )
        float triste;              // 0..1 párpado caído hacia afuera
        float enojo;               // 0..1 párpado caído hacia adentro
        float escala_izq;          // 1 = igual; <1 ojo izquierdo más chico
        float guino;               // 0..1 cierra el ojo derecho
        float lagrima;             // 0..1 lágrima que cae (crying)
        float brillo;              // 0..1 brillito blanco (loving, kissy)
        float rebote;              // 0..1 rebota de risa (laughing)
        float temblor;             // 0..1 tiembla (shocked)
        float gira;                // 0..1 ojos dando vueltas (silly)
    };

    // Crea los ojos dentro de "padre" (ocupan toda la pantalla, fondo transparente).
    void Crear(lv_obj_t* padre, int ancho_pantalla, int alto_pantalla);

    // Pone la cara de una de las 21 emociones de Xiaozhi.
    // Devuelve false si el nombre no es una emoción (p. ej. iconos del sistema).
    bool PonerEmocion(const char* emocion);

    // Giro de la cabeza en grados (-60..60). Los ojos lo compensan.
    void PonerYaw(float grados) { yaw_ = grados; }

    // ¿Juli está en reposo? (para mirar alrededor y volver a neutral sola)
    void SiEnReposo(std::function<bool()> fn) { en_reposo_ = std::move(fn); }

    // Cara de reposo (según el ánimo: happy / neutral / sad / sleepy).
    // En reposo, las otras caras vuelven a esta después de 6 s.
    void PonerCaraReposo(const char* emocion);
    const std::string& CaraReposo() const { return cara_reposo_; }

    void Mostrar(bool si);
    bool Visible() const;

    static bool EsEmocion(const char* emocion);

private:
    static void AlDibujar(lv_event_t* e);
    static void AlTick(lv_timer_t* t);
    void Tick();
    void Dibujar(lv_layer_t* capa);
    void Invalidar();
    // Rectángulo (en la pantalla) que ocupan los dos ojos con la cara actual.
    lv_area_t AreaOjos() const;

    lv_obj_t* obj_ = nullptr;
    lv_timer_t* timer_ = nullptr;
    int cx_ = 233, cy_ = 213;          // centro de la cara en la pantalla
    Cara actual_{};
    Cara objetivo_{};
    std::string emocion_ = "neutral";
    std::string cara_reposo_ = "neutral";
    uint32_t t_emocion_ = 0;           // cuándo se puso la emoción (ms)
    float mirada_x_ = 0, mirada_y_ = 0, mirada_obj_x_ = 0, mirada_obj_y_ = 0;
    uint32_t t_prox_mirada_ = 0, t_prox_parpadeo_ = 0, t_inicio_parpadeo_ = 0;
    bool parpadeando_ = false;
    float apertura_ = 1.0f;
    float yaw_ = 0, yaw_dibujado_ = 0;
    uint32_t t_anim_ = 0;              // reloj de animaciones (ms)
    lv_area_t area_anterior_{};
    bool hay_area_anterior_ = false;
    std::function<bool()> en_reposo_;
};
