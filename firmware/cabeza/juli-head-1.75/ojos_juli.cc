// =====================================================================
//  ojos_juli.cc  –  ver la explicación en ojos_juli.h
//
//  OJO: la misma tabla de caras está copiada en la vista previa del
//  navegador (firmware-cabeza/vista-previa/index.html). Si cambias un
//  número aquí, cámbialo también allá para que se vean iguales.
// =====================================================================
#include "ojos_juli.h"

#include <cmath>
#include <cstring>
#include <esp_random.h>

namespace {

constexpr float ESCALA = 1.6f;        // Wokwi (240 px de ancho) -> pantalla redonda 466 px
constexpr float SEPARACION = 50.0f;   // distancia de cada ojo al centro (px de Wokwi)
constexpr uint32_t CUADRO_MS = 40;    // 25 cuadros por segundo
constexpr uint32_t VOLVER_NEUTRAL_MS = 6000;  // en reposo, vuelve a neutral tras 6 s
const lv_color_t COLOR_OJO = lv_color_hex(0x00FFFF);    // cian
const lv_color_t COLOR_FONDO = lv_color_hex(0x000000);
const lv_color_t COLOR_BRILLO = lv_color_hex(0xFFFFFF);

using Cara = OjosJuli::Cara;

// ---------- Tabla de caras (como la tabla de recetas de un PLC) ----------
// Las 13 primeras columnas vienen de Wokwi; las 5 últimas son nuevas
// para tener una cara distinta para cada una de las 21 emociones.
struct CaraConNombre { const char* emocion; Cara cara; };
//                         ancho alto radio  dx   dy  feliz triste enojo escIzq guiño lágr brillo rebote temblor gira
const CaraConNombre kCaras[] = {
    {"neutral",     { 60,  80, 18,   0,   0,  0,   0,   0,   1,    0,   0,   0,    0,    0,    0}},
    {"happy",       { 66,  72, 22,   0,  -4,  1,   0,   0,   1,    0,   0,   0,    0,    0,    0}},
    {"laughing",    { 70,  64, 24,   0,  -6,  1,   0,   0,   1,    0,   0,   0,    1,    0,    0}},
    {"funny",       { 64,  70, 22,   0,  -2,  0.8, 0,   0,   1,  0.35,  0,   0,  0.4,    0,    0}},
    {"sad",         { 60,  70, 18,   0,  10,  0,   1,   0,   1,    0,   0,   0,    0,    0,    0}},
    {"crying",      { 58,  66, 18,   0,  12,  0,   1,   0,   1,    0,   1,   0,    0,    0,    0}},
    {"angry",       { 62,  66, 14,   0,   4,  0,   0,   1,   1,    0,   0,   0,    0,    0,    0}},
    {"loving",      { 72,  76, 24,   0,  -2,  1,   0,   0,   1,    0,   0,   1,    0,    0,    0}},
    {"embarrassed", { 56,  70, 18, -22,  16,  0, 0.4,   0,   1,    0,   0,   0,    0,    0,    0}},
    {"surprised",   { 80,  96, 38,   0,  -4,  0,   0,   0,   1,    0,   0,   0,    0,    0,    0}},
    {"shocked",     { 84, 100, 42,   0,  -6,  0,   0,   0,   1,    0,   0,   0,    0,    1,    0}},
    {"thinking",    { 54,  72, 18,  22, -16,  0,   0,   0,   1,    0,   0,   0,    0,    0,    0}},
    {"winking",     { 64,  76, 20,   0,   0, 0.6,  0,   0,   1,    1,   0,   0,    0,    0,    0}},
    {"cool",        { 70,  40, 10,   0,  -2,  0,   0, 0.2,   1,    0,   0,   0,    0,    0,    0}},
    {"relaxed",     { 64,  34, 14,   0,   6, 0.7,  0,   0,   1,    0,   0,   0,    0,    0,    0}},
    {"delicious",   { 66,  72, 22,   0,  -4,  1,   0,   0,   1,  0.5,   0,   0,  0.5,    0,    0}},
    {"kissy",       { 60,  56, 24,   0,   0, 0.5,  0,   0,   1,    1,   0,   1,    0,    0,    0}},
    {"confident",   { 64,  62, 16,   0,  -6,  0,   0, 0.3,   1,    0,   0,   0,    0,    0,    0}},
    {"sleepy",      { 66,  14,  6,   0,  12,  0, 0.2,   0,   1,    0,   0,   0,    0,    0,    0}},
    {"silly",       { 60,  60, 30,   0,   0,  0,   0,   0, 0.8,    0,   0,   0,    0,    0,    1}},
    {"confused",    { 62,  80, 20,   0,   0,  0,   0, 0.4, 0.7,    0,   0,   0,    0,    0,    0}},
};

const Cara* BuscarCara(const char* emocion) {
    if (emocion == nullptr) return nullptr;
    for (auto& c : kCaras) {
        if (strcmp(c.emocion, emocion) == 0) return &c.cara;
    }
    return nullptr;
}

uint32_t Aleatorio(uint32_t a, uint32_t b) { return a + esp_random() % (b - a + 1); }

// Rampa suave: se acerca 30 % de lo que falta en cada cuadro.
bool Acercar(float& actual, float objetivo, float minimo = 0.3f) {
    float d = objetivo - actual;
    if (fabsf(d) < minimo) {
        bool cambio = (actual != objetivo);
        actual = objetivo;
        return cambio;
    }
    actual += d * 0.3f;
    return true;
}

void Rect(lv_layer_t* capa, float x, float y, float w, float h, float r, lv_color_t color) {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = color;
    d.bg_opa = LV_OPA_COVER;
    d.radius = (int32_t)r;
    lv_area_t a = {(int32_t)x, (int32_t)y, (int32_t)(x + w) - 1, (int32_t)(y + h) - 1};
    lv_draw_rect(capa, &d, &a);
}

void Circulo(lv_layer_t* capa, float cx, float cy, float r, lv_color_t color) {
    Rect(capa, cx - r, cy - r, 2 * r, 2 * r, LV_RADIUS_CIRCLE, color);
}

void Triangulo(lv_layer_t* capa, float x1, float y1, float x2, float y2, float x3, float y3,
               lv_color_t color) {
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.color = color;
    d.opa = LV_OPA_COVER;
    d.p[0] = {(lv_value_precise_t)x1, (lv_value_precise_t)y1};
    d.p[1] = {(lv_value_precise_t)x2, (lv_value_precise_t)y2};
    d.p[2] = {(lv_value_precise_t)x3, (lv_value_precise_t)y3};
    lv_draw_triangle(capa, &d);
}

}  // namespace

bool OjosJuli::EsEmocion(const char* emocion) { return BuscarCara(emocion) != nullptr; }

// ---------------------------------------------------------------------
void OjosJuli::Crear(lv_obj_t* padre, int ancho, int alto) {
    cx_ = ancho / 2;
    cy_ = alto / 2 - 20;           // un poco arriba: abajo quedan los subtítulos
    actual_ = objetivo_ = *BuscarCara("neutral");

    obj_ = lv_obj_create(padre);
    lv_obj_remove_style_all(obj_);                     // sin fondo ni borde
    lv_obj_set_size(obj_, ancho, alto);
    lv_obj_center(obj_);
    lv_obj_remove_flag(obj_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(obj_, &OjosJuli::AlDibujar, LV_EVENT_DRAW_MAIN, this);

    // El timer corre dentro de la tarea de LVGL (no hace falta bloquear nada).
    timer_ = lv_timer_create(&OjosJuli::AlTick, CUADRO_MS, this);
    t_prox_parpadeo_ = lv_tick_get() + 2000;
}

void OjosJuli::Mostrar(bool si) {
    if (obj_ == nullptr) return;
    if (si) {
        lv_obj_remove_flag(obj_, LV_OBJ_FLAG_HIDDEN);
        lv_timer_resume(timer_);
    } else {
        lv_obj_add_flag(obj_, LV_OBJ_FLAG_HIDDEN);
        lv_timer_pause(timer_);                        // sin ojos, sin trabajo
    }
}

bool OjosJuli::Visible() const { return obj_ && !lv_obj_has_flag(obj_, LV_OBJ_FLAG_HIDDEN); }

void OjosJuli::PonerCaraReposo(const char* emocion) {
    if (BuscarCara(emocion) == nullptr || cara_reposo_ == emocion) return;
    bool estaba_en_reposo = (emocion_ == cara_reposo_);
    cara_reposo_ = emocion;
    if (estaba_en_reposo) PonerEmocion(emocion);   // cambio suave, sin esperar
}

bool OjosJuli::PonerEmocion(const char* emocion) {
    const Cara* c = BuscarCara(emocion);
    if (c == nullptr) return false;
    objetivo_ = *c;
    emocion_ = emocion;
    t_emocion_ = lv_tick_get();
    return true;
}

// ---------------------------------------------------------------------
//  Tarea cíclica (cada 40 ms), como actualizarOjos() de Wokwi
// ---------------------------------------------------------------------
void OjosJuli::AlTick(lv_timer_t* t) { static_cast<OjosJuli*>(lv_timer_get_user_data(t))->Tick(); }

void OjosJuli::Tick() {
    uint32_t ahora = lv_tick_get();
    t_anim_ = ahora;
    bool redibujar = false;
    bool reposo = en_reposo_ ? en_reposo_() : true;

    // a) En reposo, cualquier otra cara vuelve sola a la cara de reposo.
    if (reposo && emocion_ != cara_reposo_ && ahora - t_emocion_ > VOLVER_NEUTRAL_MS) {
        std::string r = cara_reposo_;
        PonerEmocion(r.c_str());
    }

    // b) Mirar alrededor de vez en cuando si está tranquila (dormida no mira)
    bool tranquila = reposo && emocion_ == cara_reposo_ && cara_reposo_ != "sleepy";
    if ((int32_t)(ahora - t_prox_mirada_) >= 0) {
        t_prox_mirada_ = ahora + Aleatorio(1500, 4500);
        mirada_obj_x_ = tranquila ? (float)Aleatorio(0, 36) - 18 : 0;
        mirada_obj_y_ = tranquila ? (float)Aleatorio(0, 16) - 8 : 0;
    }
    redibujar |= Acercar(mirada_x_, mirada_obj_x_);
    redibujar |= Acercar(mirada_y_, mirada_obj_y_);
    redibujar |= Acercar(yaw_dibujado_, yaw_);

    // c) Parpadeo cada 2,5–6 s, dura 160 ms
    apertura_ = 1.0f;
    if (!parpadeando_ && (int32_t)(ahora - t_prox_parpadeo_) >= 0) {
        parpadeando_ = true;
        t_inicio_parpadeo_ = ahora;
    }
    if (parpadeando_) {
        float t = (ahora - t_inicio_parpadeo_) / 160.0f;
        if (t >= 1.0f) {
            parpadeando_ = false;
            t_prox_parpadeo_ = ahora + Aleatorio(2500, 6000);
        } else {
            apertura_ = 1.0f - 0.95f * sinf(t * (float)M_PI);
        }
        redibujar = true;
    }

    // d) Rampa de la cara actual hacia la objetivo
    redibujar |= Acercar(actual_.ancho, objetivo_.ancho);
    redibujar |= Acercar(actual_.alto, objetivo_.alto);
    redibujar |= Acercar(actual_.radio, objetivo_.radio);
    redibujar |= Acercar(actual_.dx, objetivo_.dx);
    redibujar |= Acercar(actual_.dy, objetivo_.dy);
    float* a = &actual_.feliz;           // los 10 valores 0..1 seguidos en la estructura
    const float* o = &objetivo_.feliz;
    for (int i = 0; i < 10; i++) redibujar |= Acercar(a[i], o[i], 0.003f);

    // e) Animaciones continuas (risa, temblor, lágrima, ojos que giran)
    if (actual_.rebote > 0.01f || actual_.temblor > 0.01f || actual_.lagrima > 0.01f ||
        actual_.gira > 0.01f) {
        redibujar = true;
    }

    if (redibujar) Invalidar();
}

// Solo se redibuja el rectángulo de los ojos (antes + ahora).
void OjosJuli::Invalidar() {
    if (obj_ == nullptr) return;
    lv_area_t nueva = AreaOjos();
    lv_area_t total = nueva;
    if (hay_area_anterior_) {
        total.x1 = LV_MIN(total.x1, area_anterior_.x1);
        total.y1 = LV_MIN(total.y1, area_anterior_.y1);
        total.x2 = LV_MAX(total.x2, area_anterior_.x2);
        total.y2 = LV_MAX(total.y2, area_anterior_.y2);
    }
    area_anterior_ = nueva;
    hay_area_anterior_ = true;
    lv_obj_invalidate_area(obj_, &total);
}

lv_area_t OjosJuli::AreaOjos() const {
    // Generoso: ojo más grande posible + mirada + yaw + lágrima.
    float medio_w = (std::max(actual_.ancho, objetivo_.ancho) / 2 + 70) * ESCALA;
    float medio_h = (std::max(actual_.alto, objetivo_.alto) / 2 + 60) * ESCALA;
    lv_area_t a;
    a.x1 = (int32_t)(cx_ - SEPARACION * ESCALA - medio_w);
    a.x2 = (int32_t)(cx_ + SEPARACION * ESCALA + medio_w);
    a.y1 = (int32_t)(cy_ - medio_h);
    a.y2 = (int32_t)(cy_ + medio_h);
    return a;
}

// ---------------------------------------------------------------------
//  Dibujo (lo llama LVGL cuando toca redibujar)
// ---------------------------------------------------------------------
void OjosJuli::AlDibujar(lv_event_t* e) {
    auto* self = static_cast<OjosJuli*>(lv_event_get_user_data(e));
    self->Dibujar(lv_event_get_layer(e));
}

void OjosJuli::Dibujar(lv_layer_t* capa) {
    Cara c = actual_;
    float t = t_anim_ / 1000.0f;
    c.dx += mirada_x_ - yaw_dibujado_ * 0.35f;     // los ojos siguen el giro de la cabeza
    c.dy += mirada_y_;
    c.dy += c.rebote * 5.0f * sinf(t * 18.0f);     // risa: rebote rápido
    c.dx += c.temblor * 2.5f * sinf(t * 60.0f);    // susto: temblor
    if (c.gira > 0.01f) {                          // mareada: ojos dando vueltas
        c.dx += 12 * c.gira * cosf(t * 8.3f);
        c.dy += 12 * c.gira * sinf(t * 8.3f);
    }
    if (c.dx > 45) c.dx = 45;                      // que no se salgan del círculo
    if (c.dx < -45) c.dx = -45;

    float apertura_der = apertura_ * (1.0f - 0.92f * c.guino);
    for (int lado : {-1, +1}) {
        float apertura = (lado < 0) ? apertura_ : apertura_der;
        float esc = ((lado < 0) ? c.escala_izq : 1.0f) * ESCALA;
        float w = c.ancho * esc;
        float h = c.alto * esc * apertura;
        if (h < 6) h = 6;
        float r = c.radio * esc;
        if (r > h / 2) r = h / 2;
        if (r > w / 2) r = w / 2;
        float ox = cx_ + lado * SEPARACION * ESCALA + c.dx * ESCALA;
        float oy = cy_ + c.dy * ESCALA;
        float x0 = ox - w / 2, y0 = oy - h / 2;

        Rect(capa, x0, y0, w, h, r, COLOR_OJO);    // el ojo

        float afuera = (lado < 0) ? x0 - 3 : x0 + w + 3;    // lado de la oreja
        float adentro = (lado < 0) ? x0 + w + 3 : x0 - 3;   // lado de la nariz
        if (c.feliz > 0.05f) {      // arco negro abajo -> ojo en forma de ^
            Circulo(capa, x0 + w / 2, y0 + h + w * 0.35f, w * 0.62f * c.feliz, COLOR_FONDO);
        }
        if (c.triste > 0.05f) {     // párpado cae hacia afuera
            Triangulo(capa, afuera, y0 - 3, adentro, y0 - 3, afuera, y0 + h * 0.6f * c.triste,
                      COLOR_FONDO);
        }
        if (c.enojo > 0.05f) {      // párpado cae hacia adentro
            Triangulo(capa, adentro, y0 - 3, afuera, y0 - 3, adentro, y0 + h * 0.55f * c.enojo,
                      COLOR_FONDO);
        }
        if (c.brillo > 0.05f && apertura > 0.5f) {  // brillito de enamorada
            Circulo(capa, x0 + w * 0.32f, y0 + h * 0.3f, w * 0.13f * c.brillo, COLOR_BRILLO);
        }
        if (c.lagrima > 0.05f) {    // lágrima que cae por el lado de afuera
            float ciclo = fmodf(t, 1.6f) / 1.6f;            // 0..1 cada 1,6 s
            float lx = (lado < 0) ? x0 + w * 0.2f : x0 + w * 0.8f;
            float ly = y0 + h + 8 * ESCALA + ciclo * 30 * ESCALA;
            float lr = 6 * ESCALA * c.lagrima;
            Circulo(capa, lx, ly, lr, COLOR_OJO);
            Triangulo(capa, lx - lr, ly, lx + lr, ly, lx, ly - lr * 2.2f, COLOR_OJO);
        }
    }
}
