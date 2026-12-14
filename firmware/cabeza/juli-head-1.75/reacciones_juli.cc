// =====================================================================
//  reacciones_juli.cc  –  ver la explicación en reacciones_juli.h
//
//  Para cambiar cómo reacciona Juli, edita las tablas kEventos y kCaras:
//  una fila por situación, como una tabla de parámetros.
// =====================================================================
#include "reacciones_juli.h"

#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "application.h"
#include "board.h"
#include "display.h"
#include "juli_vida.h"
#include "mcp_server.h"
#include "sonidos_juli.h"
#include "sonidos_reacciones.h"

#define TAG "Reacciones"

namespace {

namespace sr = sonidos_reacciones;

int64_t AhoraMs() { return esp_timer_get_time() / 1000; }

constexpr int kEsperaVozMs = 15000;        // entre dos reacciones habladas
constexpr int kVentanaSacudidaMs = 30000;  // sacudidas "seguidas"
constexpr int kVentanaCaraMs = 3000;       // tras un evento, la cara no suena
constexpr int kRepiteCaraMs = 6000;        // misma cara, mismo sonido: esperar

// ---------------------------------------------------------------------
//  Tabla de eventos del cuerpo
//  clave: el evento, o una variante que decide el código:
//    SHAKE (1.ª vez), SHAKE2 (2.ª en 30 s), SHAKE3 (3.ª o más),
//    SHAKE_DORMIDA, FALL, RIGHTED (la levantan después de caerse).
//  voz_pct: probabilidad (0-100) de que además hable la IA.
//  ideas: ejemplos; se manda UNO al azar para que no diga siempre lo mismo.
// ---------------------------------------------------------------------
struct Reaccion {
    const char* clave;
    const char* donde;                   // "" = cualquiera
    const std::string_view* sonido;      // nullptr = sin sonido
    const std::string_view* sonido2;     // segundo sonido, justo después
    const char* cara;                    // "" = deja la que manda el cuerpo
    int voz_pct;
    const char* aviso;                   // situación para la IA
    const char* ideas[4];
};

const Reaccion kEventos[] = {
    {"SHAKE", "", &sr::Mareo, nullptr, "silly", 100,
     "Te acaban de sacudir y quedaste mareada. Reacciona en UNA frase corta, dramática y "
     "graciosa diciendo que estás mareada.",
     {"¡Ay, estoy mareada! Todo me da vueltas.", "¡Para, para, que veo tres Julietas!",
      "Uy… creo que mi cabeza sigue girando.", "¡Wooo! ¡Me mareé enterita!"}},
    {"SHAKE2", "", &sr::Quejido, nullptr, "confused", 100,
     "Te volvieron a sacudir y estás MUY mareada. Quéjate en una frase, exagerada y "
     "chistosa, y pide que paren.",
     {"¡Ya po, me vas a desarmar!", "¡Basta! Mis tornillos están bailando.",
      "Oye, ¡que no soy una maraca!", "Mi cerebro de robot está haciendo glu glu."}},
    {"SHAKE3", "", &sr::Llanto, nullptr, "crying", 100,
     "Te sacudieron muchas veces seguidas. Haz como que lloras, de mentira y sin asustar, "
     "di en una frase que estás mareadísima y al final ríete un poquito para que sepan "
     "que estás bien.",
     {"Buaaa… estoy mareadísima… ya, ya se me pasa, jiji.",
      "¡Snif! El mundo no para de girar… ¿me das un abrazo?",
      "Buaa, buaa… ¡mentira, jiji! Pero sí estoy mareada.", nullptr}},
    {"SHAKE_DORMIDA", "", &sr::Quejido, nullptr, "sleepy", 100,
     "Estabas durmiendo y te despertaron sacudiéndote. Quéjate medio dormida en una frase, "
     "sin enojarte de verdad.",
     {"Mmm… ¿qué pasó? Estaba soñando con pingüinos…", "Cinco minutitos más… zzz…",
      "¿Ah? ¿Ya es de día? Todo se mueve…", nullptr}},
    {"FALL", "", &sr::Golpe, &sr::Llanto, "crying", 100,
     "Te caíste y quedaste tirada. Di en una frase que te dolió un poquito (de mentira, "
     "sin asustar) y pide que te levanten.",
     {"¡Auch! Me caí… ¿me levantas?", "¡Plop! Quedé de guata. ¡Ayuda!",
      "Buaa, me caí… ¿alguien me ayuda a pararme?", nullptr}},
    {"RIGHTED", "", &sr::Carino, nullptr, "happy", 100,
     "Te acaban de levantar después de caerte. Da las gracias en una frase cariñosa.",
     {"¡Gracias! Eres mi heroína.", "Uf, mucho mejor. ¡Gracias por levantarme!",
      "¡De pie otra vez! Gracias, de verdad.", nullptr}},
    {"LIFTED", "", &sr::Volar, nullptr, "surprised", 40,
     "Te levantaron en el aire. Di algo divertido de que estás volando, en una frase.",
     {"¡Wiii, estoy volando!", "¡Mira, soy un avión! Pero bájame despacito.",
      "¡Qué alto! Desde aquí se ve todo.", nullptr}},
    {"TOUCH", "barriga", &sr::Risa, nullptr, "laughing", 50,
     "Te están haciendo cosquillas en la barriga. Ríete y di en una frase corta que tienes "
     "cosquillas.",
     {"¡Jajaja, cosquillas no!", "¡Jiji, para, para, que me río!", "¡Jajaja, soy muy cosquillosa!",
      nullptr}},
    {"TOUCH", "cabeza", &sr::Risita, nullptr, "", 25,
     "Te están acariciando la cabeza. Di en una frase corta que te gusta.",
     {"Mmm, qué rico.", "¡Me encantan los cariñitos!", "Sigue, sigue… jiji.", nullptr}},
    {"TOUCH", "espalda", &sr::Carino, nullptr, "", 0, "", {}},
    {"TOUCH", "", &sr::Sorpresa, nullptr, "", 0, "", {}},     // brazos: ¡chócala!
    {"PRESSURE", "", &sr::Carino, nullptr, "", 30,
     "Julieta te está dando la mano. Dile algo cariñoso en una frase.",
     {"¡Me encanta cuando me das la mano!", "Tu mano es mi lugar favorito.", nullptr, nullptr}},
    {"HOLD", "", &sr::Carino, nullptr, "", 0, "", {}},       // el «te extraño» lo hace la vida
    {"PROXIMITY", "", &sr::Sorpresa, nullptr, "", 0, "", {}},
};

// ---------------------------------------------------------------------
//  Tabla de caras: cuando la cara cambia y Juli está callada (la cambió
//  el cuerpo, el panel o la vida), suena un efecto. Mientras la IA habla
//  no suena nada aquí: para eso la IA tiene self.juli.sonido.
// ---------------------------------------------------------------------
struct SonidoCara {
    const char* cara;
    const std::string_view* sonido;
};
const SonidoCara kCaras[] = {
    {"happy", &sr::Risita},     {"laughing", &sr::Risa},     {"funny", &sr::Risa},
    {"sad", &sr::Suspiro},      {"crying", &sr::Llanto},     {"angry", &sr::Quejido},
    {"surprised", &sr::Sorpresa}, {"shocked", &sr::Sorpresa}, {"loving", &sr::Carino},
    {"kissy", &sr::Carino},     {"embarrassed", &sr::Risita}, {"silly", &sr::Mareo},
};

struct SonidoNombre {
    const char* nombre;
    const std::string_view* sonido;
};
const SonidoNombre kNombres[] = {
    {"risa", &sr::Risa},         {"risita", &sr::Risita},   {"llanto", &sr::Llanto},
    {"suspiro", &sr::Suspiro},   {"mareo", &sr::Mareo},     {"sorpresa", &sr::Sorpresa},
    {"quejido", &sr::Quejido},   {"carino", &sr::Carino},   {"volar", &sr::Volar},
    {"golpe", &sr::Golpe},       {"bostezo", &sonidos_juli::Bostezo},
    {"celebrar", &sonidos_juli::Celebrar},
};

bool Callada() { return Application::GetInstance().GetDeviceState() == kDeviceStateIdle; }

// Duración aproximada de un OGG (para esperar a que termine antes de hablar):
// el último granule_pos de la última página / 48 kHz.
int DuracionMs(std::string_view ogg) {
    for (size_t i = ogg.size() >= 27 ? ogg.size() - 27 : 0; i > 0; i--) {
        if (ogg.compare(i, 4, "OggS") == 0 && i + 14 <= ogg.size()) {
            uint64_t g = 0;
            for (int b = 7; b >= 0; b--) g = (g << 8) | (uint8_t)ogg[i + 6 + b];
            return (int)(g / 48);
        }
    }
    return 1000;
}

}  // namespace

// ---------------------------------------------------------------------
//  Arranque
// ---------------------------------------------------------------------
void ReaccionesJuli::Iniciar() {
    if (iniciado_) return;
    iniciado_ = true;
    xTaskCreate([](void* arg) { static_cast<ReaccionesJuli*>(arg)->Tarea(); }, "juli_reacc",
                3072, this, 2, nullptr);
}

void ReaccionesJuli::Tarea() {
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(100));
        std::vector<std::function<void()>> listos;
        {
            std::lock_guard<std::mutex> l(m_);
            int64_t ahora = AhoraMs();
            for (auto it = pendientes_.begin(); it != pendientes_.end();) {
                if (it->t_ms <= ahora) {
                    listos.push_back(std::move(it->fn));
                    it = pendientes_.erase(it);
                } else {
                    ++it;
                }
            }
        }
        for (auto& f : listos) f();
    }
}

void ReaccionesJuli::Despues(int ms, std::function<void()> fn) {
    std::lock_guard<std::mutex> l(m_);
    if (pendientes_.size() >= 8) pendientes_.erase(pendientes_.begin());
    pendientes_.push_back({AhoraMs() + ms, std::move(fn)});
}

void ReaccionesJuli::PonerNivel(const std::string& nivel) {
    std::lock_guard<std::mutex> l(m_);
    nivel_ = (nivel == "sonido" || nivel == "no") ? nivel : "voz";
}

std::string_view ReaccionesJuli::SonidoPorNombre(const std::string& nombre) {
    for (auto& n : kNombres) {
        if (nombre == n.nombre) return *n.sonido;
    }
    return {};
}

// ---------------------------------------------------------------------
//  Salidas
// ---------------------------------------------------------------------
void ReaccionesJuli::Sonar(std::string_view ogg, int retardo_ms) {
    if (ogg.empty() || !JuliVida::GetInstance().SonidosActivos()) return;
    auto tocar = [ogg]() {
        Application::GetInstance().Schedule([ogg]() { Application::GetInstance().PlaySound(ogg); });
    };
    if (retardo_ms <= 0) {
        tocar();
    } else {
        Despues(retardo_ms, tocar);
    }
}

void ReaccionesJuli::PonerCara(const std::string& emocion, int retardo_ms) {
    if (emocion.empty()) return;
    // Después de la cara que manda el cuerpo (llega justo tras el evento).
    Despues(retardo_ms, [emocion]() {
        Application::GetInstance().Schedule([emocion]() {
            if (Callada()) Board::GetInstance().GetDisplay()->SetEmotion(emocion.c_str());
        });
    });
}

// La IA lo dice con su voz. Se espera a que termine el sonido y se revisa
// otra vez que Juli siga callada (si alguien le habló, gana la conversación).
void ReaccionesJuli::Decir(const std::string& aviso, int retardo_ms) {
    std::string texto = "[aviso] " + aviso;
    int id;
    {
        std::lock_guard<std::mutex> l(m_);
        id = ++voz_id_;
    }
    Despues(retardo_ms, [this, texto, id]() {
        {
            std::lock_guard<std::mutex> l(m_);
            if (id != voz_id_) return;           // llegó una reacción más nueva
        }
        if (!Callada()) return;
        JuliVida::GetInstance().YaHablo();
        ESP_LOGI(TAG, "IA: %s", texto.c_str());
        Application::GetInstance().WakeWordInvoke(texto);
    });
}

// ---------------------------------------------------------------------
//  Eventos del cuerpo
// ---------------------------------------------------------------------
void ReaccionesJuli::AlEvento(const std::string& evento, const std::string& donde) {
    auto& vida = JuliVida::GetInstance();
    std::string fase = vida.FaseActual();
    bool dormida = (fase == "dormida");
    bool foco = vida.EnFoco();
    int64_t ahora = AhoraMs();

    std::string clave = evento;
    std::string nivel;
    {
        std::lock_guard<std::mutex> l(m_);
        nivel = nivel_;
        if (evento == "SHAKE") {
            if (ahora - t_ultima_sacudida_ms_ > kVentanaSacudidaMs) sacudidas_ = 0;
            sacudidas_++;
            t_ultima_sacudida_ms_ = ahora;
            if (dormida) clave = "SHAKE_DORMIDA";
            else if (sacudidas_ == 2) clave = "SHAKE2";
            else if (sacudidas_ >= 3) clave = "SHAKE3";
        } else if (evento == "FALL") {
            t_caida_ms_ = ahora;
        } else if (evento == "RIGHTED") {
            // Solo da las gracias si de verdad estaba caída hace poco.
            if (ahora - t_caida_ms_ > 120000) return;
            t_caida_ms_ = 0;
        }
    }
    if (nivel == "no") return;
    // Durmiendo solo la despiertan una sacudida o una caída.
    if (dormida && clave != "SHAKE_DORMIDA" && clave != "FALL" && clave != "RIGHTED") return;

    const Reaccion* r = nullptr;
    for (auto& x : kEventos) {
        if (clave == x.clave && (x.donde[0] == '\0' || donde == x.donde)) {
            r = &x;
            break;
        }
    }
    if (r == nullptr) return;
    ESP_LOGI(TAG, "Reacción %s (%s)", clave.c_str(), donde.c_str());

    bool callada = Callada();
    int espera = 150;
    {
        std::lock_guard<std::mutex> l(m_);
        t_ultimo_evento_ms_ = ahora;
    }
    // 1) Sonido al tiro (solo si no está conversando: no tapamos su voz)
    if (callada && r->sonido) {
        Sonar(*r->sonido);
        espera += DuracionMs(*r->sonido);
        if (r->sonido2) {
            Sonar(*r->sonido2, espera - 100);
            espera += DuracionMs(*r->sonido2);
        }
    }
    // 2) Cara
    if (callada) PonerCara(r->cara, 350);

    // 3) Frase de la IA en vivo
    if (nivel != "voz" || foco || !callada || r->voz_pct <= 0) return;
    if ((int)(esp_random() % 100) >= r->voz_pct) return;
    // Caerse o que la sacudan otra vez es más importante que la espera.
    bool urgente = clave == "FALL" || clave == "RIGHTED" || clave == "SHAKE2" || clave == "SHAKE3";
    {
        std::lock_guard<std::mutex> l(m_);
        if (!urgente && ahora - t_ultima_voz_ms_ < kEsperaVozMs) return;
        t_ultima_voz_ms_ = ahora;
    }
    int n = 0;
    while (n < 4 && r->ideas[n] != nullptr) n++;
    std::string aviso = r->aviso;
    if (n > 0) {
        aviso += std::string(" Por ejemplo: «") + r->ideas[esp_random() % n] +
                 "», pero dilo con tus palabras. No hagas preguntas largas.";
    }
    Decir(aviso, espera + 200);
}

// ---------------------------------------------------------------------
//  Cambio de cara
// ---------------------------------------------------------------------
void ReaccionesJuli::AlCambiarCara(const std::string& emocion) {
    const std::string_view* s = nullptr;
    for (auto& c : kCaras) {
        if (emocion == c.cara) s = c.sonido;
    }
    if (s == nullptr || !Callada()) return;
    auto& vida = JuliVida::GetInstance();
    if (vida.EnFoco() || vida.FaseActual() == "dormida") return;
    int64_t ahora = AhoraMs();
    {
        std::lock_guard<std::mutex> l(m_);
        if (nivel_ == "no") return;
        if (ahora - t_ultimo_evento_ms_ < kVentanaCaraMs) return;
        if (emocion == ultima_cara_sonada_ && ahora - t_sonido_cara_ms_ < kRepiteCaraMs) return;
        ultima_cara_sonada_ = emocion;
        t_sonido_cara_ms_ = ahora;
    }
    Sonar(*s);
}

// ---------------------------------------------------------------------
//  Herramienta MCP para la IA
// ---------------------------------------------------------------------
void ReaccionesJuli::RegistrarHerramientasMcp() {
    McpServer::GetInstance().AddTool(
        "self.juli.sonido",
        "Toca un efecto de sonido corto de Juli para acompañar una emoción fuerte: risa, "
        "risita, llanto (de mentira), suspiro, sorpresa, quejido, carino, mareo, volar, golpe, "
        "bostezo o celebrar. Úsalo poco: como máximo una vez por respuesta y solo cuando "
        "algo de verdad te da mucha risa, pena o sorpresa.",
        PropertyList({Property("nombre", kPropertyTypeString)}),
        [this](const PropertyList& props) -> ToolResult {
            std::string nombre = props["nombre"].value<std::string>();
            std::string_view s = SonidoPorNombre(nombre);
            if (s.empty()) return std::string("No existe ese sonido.");
            {
                std::lock_guard<std::mutex> l(m_);
                if (nivel_ == "no") return std::string("Los sonidos están apagados.");
                t_ultimo_evento_ms_ = AhoraMs();   // que la cara no lo repita
            }
            Sonar(s);
            return true;
        });
}
