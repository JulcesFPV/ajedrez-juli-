// =====================================================================
//  pantalla_juli.cc  –  ver la explicación en pantalla_juli.h
//
//  Regla de LVGL: los objetos de la pantalla solo se tocan con la
//  pantalla "bloqueada" (DisplayLockGuard). Los timers de LVGL ya corren
//  bloqueados, por eso ahí no hace falta.
// =====================================================================
#include "pantalla_juli.h"

#include <cJSON.h>
#include <cstring>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <material_symbols.h>

#include "application.h"
#include "assets/lang_config.h"
#include "board.h"
#include "enlace_cuerpo.h"
#include "juli_vida.h"
#include "jpeg_to_image.h"
#include "lvgl_image.h"
#include "lvgl_theme.h"
#include "mcp_server.h"

#define TAG "JuliPantalla"

PantallaJuli* PantallaJuli::instancia_ = nullptr;

namespace {
const lv_color_t CIAN = lv_color_hex(0x00FFFF);
const lv_color_t BLANCO = lv_color_hex(0xFFFFFF);
constexpr int kMaxSegundos = 3600;
constexpr size_t kMaxBytesImagen = 600 * 1024;
const char kCaracteresDigitos[] = "0123456789-:.+ ";

int64_t AhoraMs() { return esp_timer_get_time() / 1000; }

bool SoloDigitos(const std::string& s) {
    if (s.empty() || s.size() > 8) return false;
    for (char c : s) {
        if (strchr(kCaracteresDigitos, c) == nullptr) return false;
    }
    return true;
}

// ---------- Números grandes "de reloj" (7 segmentos redondeados) ----------
//   a = arriba, b = arriba derecha, c = abajo derecha, d = abajo,
//   e = abajo izquierda, f = arriba izquierda, g = medio
const uint8_t kSegmentos[10] = {
    0b0111111,  // 0: a b c d e f
    0b0000110,  // 1: b c
    0b1011011,  // 2: a b d e g
    0b1001111,  // 3: a b c d g
    0b1100110,  // 4: b c f g
    0b1101101,  // 5: a c d f g
    0b1111101,  // 6: a c d e f g
    0b0000111,  // 7: a b c
    0b1111111,  // 8: todos
    0b1101111,  // 9: a b c d f g
};

void Barra(lv_layer_t* capa, float x, float y, float w, float h) {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = CIAN;
    d.bg_opa = LV_OPA_COVER;
    d.radius = LV_RADIUS_CIRCLE;
    lv_area_t a = {(int32_t)x, (int32_t)y, (int32_t)(x + w) - 1, (int32_t)(y + h) - 1};
    lv_draw_rect(capa, &d, &a);
}

// Ancho de cada carácter, en unidades de "ancho de dígito" (W).
float AnchoCaracter(char c) {
    switch (c) {
        case ':': case '.': return 0.4f;
        case ' ': return 0.5f;
        default: return 1.0f;
    }
}

void DibujarCaracter(lv_layer_t* capa, char c, float x, float y, float W, float H, float T) {
    auto seg = [&](int s) {
        float hx = x + T * 0.6f, hw = W - T * 1.2f;          // horizontales
        float vh = H / 2 - T * 0.9f;                         // largo de las verticales
        switch (s) {
            case 0: Barra(capa, hx, y, hw, T); break;                              // a
            case 1: Barra(capa, x + W - T, y + T * 0.6f, T, vh); break;            // b
            case 2: Barra(capa, x + W - T, y + H / 2 + T * 0.3f, T, vh); break;    // c
            case 3: Barra(capa, hx, y + H - T, hw, T); break;                      // d
            case 4: Barra(capa, x, y + H / 2 + T * 0.3f, T, vh); break;            // e
            case 5: Barra(capa, x, y + T * 0.6f, T, vh); break;                    // f
            case 6: Barra(capa, hx, y + H / 2 - T / 2, hw, T); break;              // g
        }
    };
    if (c >= '0' && c <= '9') {
        for (int s = 0; s < 7; s++) {
            if (kSegmentos[c - '0'] & (1 << s)) seg(s);
        }
    } else if (c == '-') {
        seg(6);
    } else if (c == '+') {
        seg(6);
        Barra(capa, x + W / 2 - T / 2, y + H / 2 - W / 2 + T * 0.6f, T, W - T * 1.2f);
    } else if (c == ':') {
        float cw = W * 0.4f;
        Barra(capa, x + cw / 2 - T * 0.6f, y + H * 0.3f, T * 1.2f, T * 1.2f);
        Barra(capa, x + cw / 2 - T * 0.6f, y + H * 0.62f, T * 1.2f, T * 1.2f);
    } else if (c == '.') {
        float cw = W * 0.4f;
        Barra(capa, x + cw / 2 - T * 0.6f, y + H - T * 1.2f, T * 1.2f, T * 1.2f);
    }
}

std::string Texto(const cJSON* root, const char* clave) {
    const cJSON* x = cJSON_GetObjectItem(root, clave);
    if (cJSON_IsString(x)) return x->valuestring;
    if (cJSON_IsNumber(x)) {
        char b[24];
        if (x->valuedouble == (double)(long long)x->valuedouble) {
            snprintf(b, sizeof(b), "%lld", (long long)x->valuedouble);
        } else {
            snprintf(b, sizeof(b), "%g", x->valuedouble);
        }
        return b;
    }
    return "";
}
}  // namespace

// =====================================================================
//  Arranque
// =====================================================================
PantallaJuli::PantallaJuli(esp_lcd_panel_io_handle_t io, esp_lcd_panel_handle_t panel, int width,
                           int height, int offset_x, int offset_y, bool mirror_x, bool mirror_y,
                           bool swap_xy)
    : SpiLcdDisplay(io, panel, width, height, offset_x, offset_y, mirror_x, mirror_y, swap_xy) {
    instancia_ = this;
}

// La pantalla AMOLED (CO5300) solo acepta zonas que empiezan en par y
// terminan en impar: redondeamos cada zona que LVGL quiere actualizar.
void PantallaJuli::RedondearArea(lv_event_t* e) {
    lv_area_t* area = (lv_area_t*)lv_event_get_param(e);
    area->x1 = (area->x1 >> 1) << 1;
    area->y1 = (area->y1 >> 1) << 1;
    area->x2 = ((area->x2 >> 1) << 1) + 1;
    area->y2 = ((area->y2 >> 1) << 1) + 1;
}

void PantallaJuli::SetupUI() {
    // Fondo negro siempre: en AMOLED el negro es "apagado" (ahorra batería).
    SetTheme(LvglThemeManager::GetInstance().GetTheme("dark"));
    SpiLcdDisplay::SetupUI();

    DisplayLockGuard lock(this);
    lv_obj_set_style_pad_left(status_bar_, LV_HOR_RES * 0.1, 0);
    lv_obj_set_style_pad_right(status_bar_, LV_HOR_RES * 0.1, 0);
    lv_display_add_event_cb(display_, RedondearArea, LV_EVENT_INVALIDATE_AREA, nullptr);

    // Capa 1: los ojos, dentro del fondo (container_), debajo de todo lo demás.
    ojos_.Crear(container_, width_, height_);
    ojos_.SiEnReposo([]() {
        return Application::GetInstance().GetDeviceState() == kDeviceStateIdle;
    });
    ojos_.PonerEmocion(emocion_pedida_.c_str());
    lv_obj_add_flag(emoji_box_, LV_OBJ_FLAG_HIDDEN);   // sin el emoji de Xiaozhi

    // Capa 2: tarjetas, justo encima de la cara y debajo de subtítulos/estado.
    CrearCapaTarjeta();
}

// =====================================================================
//  Capa 1: la cara
// =====================================================================
bool PantallaJuli::SetEmotion(const char* emotion) {
    if (emotion == nullptr) return false;
    bool es_cara = OjosJuli::EsEmocion(emotion);
    if (es_cara) {
        DisplayLockGuard lock(this);
        // Xiaozhi pone "neutral" al terminar de hablar: usamos la cara de
        // reposo (depende del ánimo de Juli y de si está dormida).
        std::string cara = strcmp(emotion, "neutral") == 0 ? ojos_.CaraReposo() : emotion;
        emocion_pedida_ = cara;
        ojos_.PonerEmocion(cara.c_str());
        if (emoji_box_) lv_obj_add_flag(emoji_box_, LV_OBJ_FLAG_HIDDEN);
        bool hay_tarjeta = tarjeta_ && !lv_obj_has_flag(tarjeta_, LV_OBJ_FLAG_HIDDEN);
        ojos_.Mostrar(!hay_tarjeta);
    } else {
        // Íconos del sistema (wifi, descarga, error...): los muestra Xiaozhi como siempre.
        {
            DisplayLockGuard lock(this);
            ojos_.Mostrar(false);
            if (emoji_box_) lv_obj_remove_flag(emoji_box_, LV_OBJ_FLAG_HIDDEN);
        }
        SpiLcdDisplay::SetEmotion(emotion);
    }
    // El enlace decide si el cuerpo hace el gesto de esa emoción.
    EnlaceCuerpo::GetInstance().AlCambiarEmocion(emotion);
    return true;
}

void PantallaJuli::PonerCaraReposo(const char* emocion) {
    DisplayLockGuard lock(this);
    ojos_.PonerCaraReposo(emocion);
}

bool PantallaJuli::HayTarjeta() {
    DisplayLockGuard lock(this);
    return tarjeta_ && !lv_obj_has_flag(tarjeta_, LV_OBJ_FLAG_HIDDEN);
}

void PantallaJuli::SetChatMessage(const char* role, const char* content) {
    if (content != nullptr && strncmp(content, "[aviso]", 7) == 0) {
        return;   // texto interno para la IA: Julieta no necesita leerlo
    }
    if (role != nullptr && strcmp(role, "user") == 0 && content != nullptr && content[0] != '\0') {
        JuliVida::GetInstance().AlInteractuar("charla");
    }
    SpiLcdDisplay::SetChatMessage(role, content);
}

void PantallaJuli::PonerYaw(float grados) { ojos_.PonerYaw(grados); }

// =====================================================================
//  Capa 2: tarjetas
// =====================================================================
void PantallaJuli::CrearCapaTarjeta() {
    auto tema = static_cast<LvglTheme*>(current_theme_);
    auto screen = lv_screen_active();

    tarjeta_ = lv_obj_create(screen);
    lv_obj_remove_style_all(tarjeta_);
    lv_obj_set_size(tarjeta_, width_, height_);
    lv_obj_center(tarjeta_);
    lv_obj_set_style_bg_color(tarjeta_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(tarjeta_, LV_OPA_COVER, 0);
    lv_obj_remove_flag(tarjeta_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(tarjeta_, LV_OBJ_FLAG_HIDDEN);
    // Justo encima del emoji de Xiaozhi -> debajo de la barra de estado y subtítulos.
    lv_obj_move_to_index(tarjeta_, lv_obj_get_index(emoji_box_) + 1);

    img_ = lv_image_create(tarjeta_);
    lv_obj_center(img_);

    lbl_titulo_ = lv_label_create(tarjeta_);
    lv_obj_set_width(lbl_titulo_, width_ * 0.7);
    lv_label_set_long_mode(lbl_titulo_, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(lbl_titulo_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(lbl_titulo_, CIAN, 0);
    lv_obj_align(lbl_titulo_, LV_ALIGN_TOP_MID, 0, height_ * 0.16);

    digitos_ = lv_obj_create(tarjeta_);
    lv_obj_remove_style_all(digitos_);
    lv_obj_set_size(digitos_, width_ * 0.86, height_ * 0.36);
    lv_obj_align(digitos_, LV_ALIGN_CENTER, 0, -height_ * 0.03);
    lv_obj_add_event_cb(digitos_, AlDibujarDigitos, LV_EVENT_DRAW_MAIN, this);

    // Respaldo para "números" con letras: el texto normal, agrandado ×2.
    lbl_valor_ = lv_label_create(tarjeta_);
    lv_obj_set_style_text_color(lbl_valor_, CIAN, 0);
    lv_obj_align(lbl_valor_, LV_ALIGN_CENTER, 0, -height_ * 0.03);
    lv_obj_set_style_transform_scale(lbl_valor_, 512, 0);

    // Íconos: la letra de íconos de Xiaozhi (30 px), agrandada ×4.
    lbl_icono_ = lv_label_create(tarjeta_);
    lv_obj_set_style_text_font(lbl_icono_, tema->large_icon_font()->font(), 0);
    lv_obj_set_style_text_color(lbl_icono_, CIAN, 0);
    lv_obj_align(lbl_icono_, LV_ALIGN_CENTER, 0, -height_ * 0.06);
    lv_obj_set_style_transform_scale(lbl_icono_, 1024, 0);

    lbl_texto_ = lv_label_create(tarjeta_);
    lv_obj_set_width(lbl_texto_, width_ * 0.74);
    lv_label_set_long_mode(lbl_texto_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(lbl_texto_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(lbl_texto_, BLANCO, 0);

    LimpiarTarjeta();
}

// Con la pantalla bloqueada: deja la tarjeta vacía y sin timers.
void PantallaJuli::LimpiarTarjeta() {
    if (timer_fin_) { lv_timer_delete(timer_fin_); timer_fin_ = nullptr; }
    if (timer_cuenta_) { lv_timer_delete(timer_cuenta_); timer_cuenta_ = nullptr; }
    for (lv_obj_t* o : {img_, lbl_titulo_, digitos_, lbl_valor_, lbl_icono_, lbl_texto_}) {
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
    lv_image_set_src(img_, nullptr);
    imagen_.reset();               // libera la imagen (está en PSRAM)
    valor_digitos_.clear();
}

void PantallaJuli::ProgramarFin(int segundos) {
    if (timer_fin_) { lv_timer_delete(timer_fin_); timer_fin_ = nullptr; }
    if (segundos <= 0) return;     // 0 = se queda hasta que la quiten
    timer_fin_ = lv_timer_create(AlFinTarjeta, segundos * 1000, this);
    lv_timer_set_repeat_count(timer_fin_, 1);
}

void PantallaJuli::AlFinTarjeta(lv_timer_t* t) {
    auto* self = static_cast<PantallaJuli*>(lv_timer_get_user_data(t));
    self->timer_fin_ = nullptr;    // LVGL lo borra solo (repeat_count = 1)
    self->VolverALaCara();
}

void PantallaJuli::VolverALaCara() {
    DisplayLockGuard lock(this);
    if (tarjeta_ == nullptr) return;
    LimpiarTarjeta();
    lv_obj_add_flag(tarjeta_, LV_OBJ_FLAG_HIDDEN);
    ojos_.Mostrar(true);
}

void PantallaJuli::PonerValorGrande(const std::string& valor) {
    if (SoloDigitos(valor)) {
        valor_digitos_ = valor;
        lv_obj_remove_flag(digitos_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(lbl_valor_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_invalidate(digitos_);
    } else {
        lv_label_set_text(lbl_valor_, valor.c_str());
        lv_obj_remove_flag(lbl_valor_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(digitos_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_update_layout(lbl_valor_);
        lv_obj_set_style_transform_pivot_x(lbl_valor_, lv_obj_get_width(lbl_valor_) / 2, 0);
        lv_obj_set_style_transform_pivot_y(lbl_valor_, lv_obj_get_height(lbl_valor_) / 2, 0);
    }
}

void PantallaJuli::AlDibujarDigitos(lv_event_t* e) {
    auto* self = static_cast<PantallaJuli*>(lv_event_get_user_data(e));
    const std::string& v = self->valor_digitos_;
    if (v.empty()) return;
    lv_area_t zona;
    lv_obj_get_coords(self->digitos_, &zona);
    float zw = lv_area_get_width(&zona), zh = lv_area_get_height(&zona);

    // Tamaño: dígitos de alto = toda la zona, y si no caben a lo ancho, más chicos.
    float H = zh, W = H * 0.55f, gap = W * 0.22f;
    float total = 0;
    for (char c : v) total += AnchoCaracter(c) * W + gap;
    total -= gap;
    if (total > zw) {
        float k = zw / total;
        H *= k; W *= k; gap *= k; total = zw;
    }
    float T = W * 0.2f;    // grosor de las barras
    float x = zona.x1 + (zw - total) / 2;
    float y = zona.y1 + (zh - H) / 2;
    lv_layer_t* capa = lv_event_get_layer(e);
    for (char c : v) {
        DibujarCaracter(capa, c, x, y, W, H, T);
        x += AnchoCaracter(c) * W + gap;
    }
}

// ---------- Temporizador ----------
void PantallaJuli::AlTickTemporizador(lv_timer_t* t) {
    static_cast<PantallaJuli*>(lv_timer_get_user_data(t))->ActualizarTemporizador();
}

void PantallaJuli::ActualizarTemporizador() {
    int64_t resta = fin_cuenta_ms_ - AhoraMs();
    int seg = resta > 0 ? (int)((resta + 999) / 1000) : 0;
    char b[24];
    snprintf(b, sizeof(b), "%d:%02d", seg / 60, seg % 60);
    if (valor_digitos_ != b) PonerValorGrande(b);
    if (seg > 0) return;

    // ¡Terminó!
    lv_timer_delete(timer_cuenta_);
    timer_cuenta_ = nullptr;
    lv_label_set_text(lbl_texto_, "¡Tiempo!");
    lv_obj_remove_flag(lbl_texto_, LV_OBJ_FLAG_HIDDEN);
    emocion_pedida_ = "surprised";
    ojos_.PonerEmocion("surprised");              // al volver a la cara, sorprendida
    if (sonido_cuenta_) {
        Application::GetInstance().Schedule([]() {
            Application::GetInstance().PlaySound(Lang::Sounds::OGG_POPUP);
        });
    }
    ProgramarFin(6);
}

// ---------- Mostrar una tarjeta ----------
std::string PantallaJuli::MostrarTarjeta(const Tarjeta& t) {
    if (tarjeta_ == nullptr) return "pantalla no lista";
    int seg = t.segundos;
    if (seg < 0 || seg > kMaxSegundos) return "segundos: entre 0 y 3600";

    if (t.tipo == "imagen") {
        if (t.url.rfind("http://", 0) != 0 && t.url.rfind("https://", 0) != 0) {
            return "la imagen necesita una url http(s)";
        }
        if (descargando_.exchange(true)) return "ya estoy bajando otra imagen";
        url_pendiente_ = t.url;
        segundos_imagen_ = seg;
        // Mientras baja: tarjeta con ícono de descarga.
        Tarjeta espera;
        espera.tipo = "icono";
        espera.icono = "cloud_download";
        espera.texto = t.texto.empty() ? "Cargando..." : t.texto;
        espera.segundos = 0;
        MostrarTarjeta(espera);
        if (xTaskCreate(TareaDescarga, "juli_img", 8192, this, 2, nullptr) != pdPASS) {
            descargando_ = false;
            VolverALaCara();
            return "sin memoria para bajar la imagen";
        }
        return "";
    }

    // Primero se revisa todo; si algo falta, la pantalla no cambia.
    const char* glifo = nullptr;
    if (t.tipo == "texto") {
        if (t.texto.empty()) return "falta el texto";
    } else if (t.tipo == "numero") {
        if (t.valor.empty() || t.valor.size() > 12) return "valor: entre 1 y 12 caracteres";
    } else if (t.tipo == "icono") {
        glifo = material_symbols_get_utf8(t.icono.c_str());
        if (glifo == nullptr) return "ícono desconocido: " + t.icono;
    } else if (t.tipo == "temporizador") {
        if (seg <= 0) return "el temporizador necesita segundos (1 a 3600)";
    } else {
        return "tipo desconocido: " + t.tipo;
    }

    DisplayLockGuard lock(this);
    LimpiarTarjeta();
    // El texto va al centro si va solo, y abajo si acompaña a un número o ícono.
    lv_obj_align(lbl_texto_, LV_ALIGN_CENTER, 0, t.tipo == "texto" ? 0 : height_ * 0.24);

    if (t.tipo == "numero") {
        PonerValorGrande(t.valor);
    } else if (t.tipo == "icono") {
        lv_label_set_text(lbl_icono_, glifo);
        lv_obj_remove_flag(lbl_icono_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_update_layout(lbl_icono_);
        lv_obj_set_style_transform_pivot_x(lbl_icono_, lv_obj_get_width(lbl_icono_) / 2, 0);
        lv_obj_set_style_transform_pivot_y(lbl_icono_, lv_obj_get_height(lbl_icono_) / 2, 0);
    } else if (t.tipo == "temporizador") {
        fin_cuenta_ms_ = AhoraMs() + seg * 1000LL;
        sonido_cuenta_ = t.sonido;
        timer_cuenta_ = lv_timer_create(AlTickTemporizador, 250, this);
        ActualizarTemporizador();
        seg = 0;      // la tarjeta se va sola cuando termina la cuenta
    }

    std::string titulo = t.titulo;
    if (titulo.empty() && t.tipo == "temporizador") titulo = "Temporizador";
    if (!titulo.empty()) {
        lv_label_set_text(lbl_titulo_, titulo.c_str());
        lv_obj_remove_flag(lbl_titulo_, LV_OBJ_FLAG_HIDDEN);
    }
    if (!t.texto.empty()) {
        lv_label_set_text(lbl_texto_, t.texto.c_str());
        lv_obj_remove_flag(lbl_texto_, LV_OBJ_FLAG_HIDDEN);
    }
    ojos_.Mostrar(false);
    lv_obj_remove_flag(tarjeta_, LV_OBJ_FLAG_HIDDEN);
    ProgramarFin(seg);
    return "";
}

// ---------- Imagen por internet (en su propia tarea, sin trabar nada) ----------
void PantallaJuli::TareaDescarga(void* arg) {
    auto* self = static_cast<PantallaJuli*>(arg);
    std::string url = self->url_pendiente_;
    std::string error;
    uint8_t* pixeles = nullptr;
    size_t largo = 0, w = 0, h = 0, stride = 0;

    auto network = Board::GetInstance().GetNetwork();
    auto http = network ? network->CreateHttp(0) : nullptr;
    if (!http) {
        error = "sin red";
    } else {
        http->SetTimeout(15000);
        if (!http->Open("GET", url)) {
            error = "no pude conectar";
        } else if (auto st = http->GetStatusCode(); !st || *st != 200) {
            error = "el servidor no la dio";
        } else if (http->GetBodyLength() > kMaxBytesImagen) {
            error = "imagen demasiado grande (máx. 600 KB)";
        } else {
            std::string datos = http->ReadAll();
            if (datos.size() < 4 || (uint8_t)datos[0] != 0xFF || (uint8_t)datos[1] != 0xD8) {
                error = "solo se pueden mostrar JPG";
            } else if (jpeg_to_image_fit((const uint8_t*)datos.data(), datos.size(), 466, 466,
                                         &pixeles, &largo, &w, &h, &stride) != ESP_OK) {
                error = "no pude abrir el JPG";
            }
        }
        http->Close();
    }

    if (!error.empty()) {
        ESP_LOGW(TAG, "Imagen %s: %s", url.c_str(), error.c_str());
        if (pixeles) heap_caps_free(pixeles);
        Tarjeta t;
        t.tipo = "icono";
        t.icono = "warning";
        t.texto = error;
        t.segundos = 4;
        self->descargando_ = false;
        self->MostrarTarjeta(t);
    } else {
        auto img = std::make_unique<LvglAllocatedImage>(pixeles, largo, (int)w, (int)h,
                                                        (int)stride, LV_COLOR_FORMAT_RGB565);
        DisplayLockGuard lock(self);
        self->LimpiarTarjeta();
        self->imagen_ = std::move(img);
        lv_image_set_src(self->img_, self->imagen_->image_dsc());
        lv_obj_center(self->img_);
        lv_obj_remove_flag(self->img_, LV_OBJ_FLAG_HIDDEN);
        self->ojos_.Mostrar(false);
        lv_obj_remove_flag(self->tarjeta_, LV_OBJ_FLAG_HIDDEN);
        self->ProgramarFin(self->segundos_imagen_);
        self->descargando_ = false;
    }
    vTaskDelete(nullptr);
}

// =====================================================================
//  Órdenes por MQTT / HTTP
//   {"cmd":"pantalla","tipo":"numero","valor":"2-1","titulo":"Ajedrez","segundos":8}
//   {"cmd":"pantalla","tipo":"cara"}   -> vuelve a la cara
// =====================================================================
std::string PantallaJuli::AplicarOrdenJson(const std::string& json) {
    cJSON* root = cJSON_Parse(json.c_str());
    if (root == nullptr) return "JSON inválido";
    Tarjeta t;
    t.tipo = Texto(root, "tipo");
    t.titulo = Texto(root, "titulo");
    t.texto = Texto(root, "texto");
    t.valor = Texto(root, "valor");
    t.icono = Texto(root, "icono");
    t.url = Texto(root, "url");
    const cJSON* s = cJSON_GetObjectItem(root, "segundos");
    if (cJSON_IsNumber(s)) t.segundos = s->valueint;
    cJSON_Delete(root);
    if (t.tipo == "cara") {
        VolverALaCara();
        return "";
    }
    return MostrarTarjeta(t);
}

// =====================================================================
//  Herramientas para la IA
// =====================================================================
void PantallaJuli::RegistrarHerramientasMcp() {
    auto& mcp = McpServer::GetInstance();
    auto resultado = [](const std::string& error) -> ToolResult {
        if (!error.empty()) return std::unexpected(error);
        return true;
    };

    mcp.AddTool(
        "self.screen.show_text",
        "Muestra un texto corto en la pantalla redonda (tapa la cara un rato y luego vuelve). "
        "Úsalo para palabras, listas cortas o respuestas que conviene leer.",
        PropertyList({Property("text", kPropertyTypeString),
                      Property("title", kPropertyTypeString, std::string("")),
                      Property("seconds", kPropertyTypeInteger, 8, 0, 600)}),
        [this, resultado](const PropertyList& p) -> ToolResult {
            Tarjeta t;
            t.tipo = "texto";
            t.texto = p["text"].value<std::string>();
            t.titulo = p["title"].value<std::string>();
            t.segundos = p["seconds"].value<int>();
            return resultado(MostrarTarjeta(t));
        });

    mcp.AddTool(
        "self.screen.show_number",
        "Muestra un número grande en la pantalla, estilo reloj (puntajes, resultados, la hora, "
        "una cuenta). value admite dígitos y los signos - : . + (p. ej. \"7\", \"2-1\", \"12:30\"). "
        "caption es un texto chico debajo.",
        PropertyList({Property("value", kPropertyTypeString),
                      Property("title", kPropertyTypeString, std::string("")),
                      Property("caption", kPropertyTypeString, std::string("")),
                      Property("seconds", kPropertyTypeInteger, 8, 0, 600)}),
        [this, resultado](const PropertyList& p) -> ToolResult {
            Tarjeta t;
            t.tipo = "numero";
            t.valor = p["value"].value<std::string>();
            t.titulo = p["title"].value<std::string>();
            t.texto = p["caption"].value<std::string>();
            t.segundos = p["seconds"].value<int>();
            return resultado(MostrarTarjeta(t));
        });

    mcp.AddTool(
        "self.screen.show_icon",
        "Muestra un ícono grande en la pantalla con un texto opcional. Íconos: star, favorite "
        "(corazón), check_circle, warning, alarm, schedule, music_note, sports_esports, home, "
        "mail, notifications, explore, language, calculate, calendar_month, photo_camera, "
        "headphones, wifi, help, info, person, search.",
        PropertyList({Property("icon", kPropertyTypeString),
                      Property("text", kPropertyTypeString, std::string("")),
                      Property("seconds", kPropertyTypeInteger, 5, 0, 600)}),
        [this, resultado](const PropertyList& p) -> ToolResult {
            Tarjeta t;
            t.tipo = "icono";
            t.icono = p["icon"].value<std::string>();
            t.texto = p["text"].value<std::string>();
            t.segundos = p["seconds"].value<int>();
            return resultado(MostrarTarjeta(t));
        });

    mcp.AddTool(
        "self.screen.show_image",
        "Muestra una imagen JPG de internet en la pantalla redonda (url http o https, máximo "
        "600 KB). Solo imágenes apropiadas para una niña de 11 años.",
        PropertyList({Property("url", kPropertyTypeString),
                      Property("seconds", kPropertyTypeInteger, 10, 0, 600)}),
        [this, resultado](const PropertyList& p) -> ToolResult {
            Tarjeta t;
            t.tipo = "imagen";
            t.url = p["url"].value<std::string>();
            t.segundos = p["seconds"].value<int>();
            return resultado(MostrarTarjeta(t));
        });

    mcp.AddTool(
        "self.screen.start_timer",
        "Pone un temporizador con cuenta regresiva en la pantalla (por ejemplo para estudiar, "
        "lavarse los dientes o un juego). Al terminar suena y dice ¡Tiempo!",
        PropertyList({Property("seconds", kPropertyTypeInteger, 60, 1, 3600),
                      Property("title", kPropertyTypeString, std::string(""))}),
        [this, resultado](const PropertyList& p) -> ToolResult {
            Tarjeta t;
            t.tipo = "temporizador";
            t.segundos = p["seconds"].value<int>();
            t.titulo = p["title"].value<std::string>();
            return resultado(MostrarTarjeta(t));
        });

    mcp.AddTool(
        "self.screen.show_face",
        "Quita lo que esté en la pantalla (texto, número, imagen, temporizador) y vuelve a "
        "mostrar la cara del robot.",
        PropertyList(),
        [this](const PropertyList&) -> ToolResult {
            VolverALaCara();
            return true;
        });
}
