// =====================================================================
//  enlace_cuerpo.cc  –  ver la explicación en enlace_cuerpo.h
//
//  Regla importante de Xiaozhi: la pantalla y la conversación solo se
//  tocan desde la tarea principal. Por eso, cuando llega algo por la UART,
//  no cambiamos la cara aquí mismo: lo "agendamos" con app.Schedule(...)
//  (como pasarle una orden al ciclo principal de un PLC).
// =====================================================================
#include "enlace_cuerpo.h"

#include <cstring>
#include <vector>
#include <cJSON.h>
#include <driver/uart.h>
#include <esp_log.h>

#include "application.h"
#include "board.h"
#include "config.h"
#include "display.h"
#include "mcp_server.h"
#include "juli_vida.h"
#include "reacciones_juli.h"
#include "pantalla_juli.h"

#define TAG "JuliCuerpo"

namespace {

// ---------- Tablas (como las tablas de datos de un PLC) ----------

// Las 21 emociones de Xiaozhi que el cuerpo entiende (PROTOCOLO.md).
// "neutral" está en la lista del cuerpo, pero NO la reenviamos: Xiaozhi la
// pone cada vez que termina de hablar y cortaría los gestos del cuerpo.
const char* const kEmocionesXiaozhi[] = {
    "happy",    "laughing", "funny",     "sad",       "angry",    "crying",
    "loving",   "embarrassed", "surprised", "shocked", "thinking", "winking",
    "cool",     "relaxed",  "delicious", "kissy",     "confident", "sleepy",
    "silly",    "confused",
};

// Gestos propios del cuerpo (gestos.cpp) que la IA puede pedir.
const char* const kGestosCuerpo[] = {
    "reposo",  "feliz",   "triste",   "sorpresa", "saludo",   "baile",
    "caricia", "chocala", "chocala_izq", "mano",  "timida",   "volando",
    "mareada", "aburrida", "enojada", "pensando", "dormida",  "confundida",
    "carino",  "orgullosa", "guino",
    // v3 (vida de Juli)
    "bostezo", "despertar", "sueno", "celebrar", "te_extrano", "mensaje", "animo",
    "reposo_noche",
};

// Reacción local a cada evento del cuerpo (doc maestro A12).
// La cara la manda el cuerpo justo después con {"emotion":...}.
struct ReaccionEvento {
    const char* evento;   // "TOUCH", "PRESSURE"...
    const char* donde;    // "cabeza", "brazo_izq"... ("" = cualquiera)
    const char* frase;    // lo que se escribe en pantalla ("" = nada)
    const char* para_ia;  // cómo se lo contamos a la IA (modo experimental)
    const char* icono;    // tarjeta con ícono 2 s antes de la cara ("" = no)
};
const ReaccionEvento kReacciones[] = {
    {"TOUCH",     "cabeza",    "Mmm, qué rico.",                    "Me acaban de acariciar la cabeza.", ""},
    {"TOUCH",     "brazo_izq", "¡Chócala!",                         "Me tocaron el brazo izquierdo.", ""},
    {"TOUCH",     "brazo_der", "¡Chócala!",                         "Me tocaron el brazo derecho.", ""},
    {"TOUCH",     "espalda",   "",                                  "Me tocaron la espalda.", ""},
    {"TOUCH",     "barriga",   "",                                  "Me tocaron la barriga.", ""},
    {"PRESSURE",  "",          "¡Me estás dando la mano!",          "Me están dando la mano.", "favorite"},
    {"PROXIMITY", "",          "¡Ah! Hola, no te vi llegar.",       "Alguien se acercó de golpe.", ""},
    {"LIFTED",    "",          "¡Estoy volando! Bájame despacito.", "Me levantaron de la mesa.", ""},
    {"PLACED",    "",          "",                                  "Me dejaron otra vez en la mesa.", ""},
    {"SHAKE",     "",          "¡Ay, me estás moviendo!",           "Me están sacudiendo.", ""},
    {"FALL",      "",          "¡Auch! Me caí…",                     "Me caí.", ""},
    {"RIGHTED",   "",          "¡Gracias por levantarme!",          "Me levantaron después de caerme.", ""},
};

template <size_t N>
bool EstaEnLista(const char* const (&lista)[N], const std::string& nombre) {
    for (auto* x : lista) {
        if (nombre == x) return true;
    }
    return false;
}

int64_t AhoraUs() { return esp_timer_get_time(); }

}  // namespace

// ---------------------------------------------------------------------
//  Arranque
// ---------------------------------------------------------------------
void EnlaceCuerpo::Iniciar() {
    if (iniciado_) return;
    iniciado_ = true;

    // 1) UART: 115200 8N1 en GPIO17 (TX) / GPIO18 (RX)
    uart_config_t cfg = {};
    cfg.baud_rate = JULI_UART_BAUD;
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    ESP_ERROR_CHECK(uart_driver_install(JULI_UART_NUM, 1024, 1024, 0, nullptr, 0));
    ESP_ERROR_CHECK(uart_param_config(JULI_UART_NUM, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(JULI_UART_NUM, JULI_UART_TX_PIN, JULI_UART_RX_PIN,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    // Si el cable está suelto, que el RX no quede "al aire" leyendo ruido.
    gpio_pullup_en(JULI_UART_RX_PIN);

    // 2) Tarea que lee la UART (prioridad baja, no molesta al audio)
    xTaskCreate(
        [](void* arg) { static_cast<EnlaceCuerpo*>(arg)->TareaLectura(); },
        "juli_cuerpo", 4096, this, 3, nullptr);

    // 3) Latido cada 500 ms (también revisa el watchdog del cuerpo)
    esp_timer_create_args_t args = {};
    args.callback = [](void* arg) { static_cast<EnlaceCuerpo*>(arg)->Latido(); };
    args.arg = this;
    args.dispatch_method = ESP_TIMER_TASK;
    args.name = "juli_latido";
    ESP_ERROR_CHECK(esp_timer_create(&args, &temporizador_latido_));
    ESP_ERROR_CHECK(esp_timer_start_periodic(temporizador_latido_, JULI_LATIDO_MS * 1000));

    ESP_LOGI(TAG, "Enlace con el cuerpo listo (UART%d TX=%d RX=%d)", JULI_UART_NUM,
             JULI_UART_TX_PIN, JULI_UART_RX_PIN);
}

// ---------------------------------------------------------------------
//  Salida: una línea JSON terminada en \n
// ---------------------------------------------------------------------
void EnlaceCuerpo::EnviarLinea(const std::string& linea) {
    if (!iniciado_) return;
    std::string l = linea + "\n";
    // uart_write_bytes ya es seguro entre tareas: la línea sale entera.
    uart_write_bytes(JULI_UART_NUM, l.data(), l.size());
    if (linea.rfind("{\"hb\"", 0) != 0) {  // el latido no se registra (sería mucho)
        ESP_LOGI(TAG, "-> %s", linea.c_str());
    }
}

void EnlaceCuerpo::Latido() {
    // Latido hacia el cuerpo
    EnviarLinea("{\"hb\":" + std::to_string(++contador_latido_) + "}");

    // Watchdog: ¿el cuerpo sigue hablando?
    if (!visto_alguna_vez_.load()) return;
    bool vivo = (AhoraUs() - t_ultimo_mensaje_us_.load()) < (int64_t)JULI_CUERPO_TIMEOUT_MS * 1000;
    if (vivo == conectado_.load()) return;  // sin cambio
    conectado_.store(vivo);

    ESP_LOGW(TAG, "%s", vivo ? "Cuerpo conectado otra vez" : "¡Se perdió el cuerpo!");
    AvisarCambioEstado();
    Application::GetInstance().Schedule([vivo]() {
        auto display = Board::GetInstance().GetDisplay();
        display->ShowNotification(vivo ? "Cuerpo conectado" : "Cuerpo desconectado", 3000);
    });
}

// ---------------------------------------------------------------------
//  Entrada: junta caracteres hasta '\n' (igual que el cuerpo)
// ---------------------------------------------------------------------
void EnlaceCuerpo::TareaLectura() {
    uint8_t buf[64];
    std::string linea;
    linea.reserve(JULI_LINEA_MAX + 1);
    while (true) {
        int n = uart_read_bytes(JULI_UART_NUM, buf, sizeof(buf), pdMS_TO_TICKS(50));
        for (int i = 0; i < n; i++) {
            char c = (char)buf[i];
            if (c == '\n' || c == '\r') {
                if (!linea.empty()) ProcesarLinea(linea);
                linea.clear();
            } else if (c >= 32 && c < 127) {           // solo ASCII imprimible
                if (linea.size() < JULI_LINEA_MAX) {
                    linea += c;
                } else {
                    linea.clear();                      // línea demasiado larga: basura
                }
            }
        }
    }
}

void EnlaceCuerpo::ProcesarLinea(const std::string& linea) {
    // El XIAO saca mensajes de arranque por la misma UART: todo lo que no
    // sea JSON válido se ignora en silencio (PROTOCOLO.md, capa física).
    if (linea[0] != '{') return;
    cJSON* root = cJSON_Parse(linea.c_str());
    if (root == nullptr) return;

    // Cualquier JSON válido cuenta como "el cuerpo está vivo".
    t_ultimo_mensaje_us_.store(AhoraUs());
    if (!visto_alguna_vez_.exchange(true)) {
        ESP_LOGI(TAG, "Primer mensaje del cuerpo");
    }

    cJSON* hb = cJSON_GetObjectItem(root, "hb");
    cJSON* evento = cJSON_GetObjectItem(root, "event");
    cJSON* emocion = cJSON_GetObjectItem(root, "emotion");
    cJSON* status = cJSON_GetObjectItem(root, "status");

    if (hb != nullptr) {
        // {"hb":N,"state":"REPOSO"}
        cJSON* state = cJSON_GetObjectItem(root, "state");
        bool cambio = false;
        if (cJSON_IsString(state)) {
            std::lock_guard<std::mutex> lock(mutex_estado_);
            cambio = (estado_cuerpo_ != state->valuestring);
            estado_cuerpo_ = state->valuestring;
        }
        if (cambio) AvisarCambioEstado();
        // v3: el cuerpo dice en qué modo está; si no es el que queremos, se reenvía.
        cJSON* modo = cJSON_GetObjectItem(root, "modo");
        if (cJSON_IsString(modo)) JuliVida::GetInstance().AlModoDelCuerpo(modo->valuestring);
        // Cuerpo v2 (pendiente): "servos":[yaw,pitch,izq,der] -> los ojos siguen el yaw.
        cJSON* servos = cJSON_GetObjectItem(root, "servos");
        if (cJSON_IsArray(servos) && cJSON_GetArraySize(servos) > 0 && PantallaJuli::Instancia()) {
            cJSON* yaw = cJSON_GetArrayItem(servos, 0);
            if (cJSON_IsNumber(yaw)) PantallaJuli::Instancia()->PonerYaw((float)yaw->valuedouble);
        }
    } else if (cJSON_IsString(evento)) {
        // {"event":"TOUCH","where":"cabeza"}
        cJSON* donde = cJSON_GetObjectItem(root, "where");
        if (al_evento_) al_evento_(linea);   // a la nube, tal cual llegó
        std::string d = cJSON_IsString(donde) ? donde->valuestring : "";
        AlRecibirEvento(evento->valuestring, d);
        JuliVida::GetInstance().AlEventoCuerpo(evento->valuestring, d);   // ánimo, te extraño
        ReaccionesJuli::GetInstance().AlEvento(evento->valuestring, d);   // sonido + voz
    } else if (cJSON_IsString(emocion)) {
        // {"emotion":"relaxed"}
        AlRecibirEmocion(emocion->valuestring);
    } else if (cJSON_IsString(status)) {
        // {"status":"ok","action":"feliz","completed":true}
        cJSON* action = cJSON_GetObjectItem(root, "action");
        cJSON* msg = cJSON_GetObjectItem(root, "msg");
        cJSON* completed = cJSON_GetObjectItem(root, "completed");
        {
            std::lock_guard<std::mutex> lock(mutex_estado_);
            ultimo_ack_ = std::string(status->valuestring) + " " +
                          (cJSON_IsString(action) ? action->valuestring : "?");
            if (cJSON_IsString(msg)) ultimo_ack_ += std::string(" (") + msg->valuestring + ")";
            // ACK "ok": completed=false -> empezó ese gesto; true -> terminó.
            if (strcmp(status->valuestring, "ok") == 0 && cJSON_IsString(action)) {
                gesto_actual_ = cJSON_IsTrue(completed) ? "" : action->valuestring;
            }
        }
        ESP_LOGI(TAG, "<- %s", linea.c_str());
        AvisarCambioEstado();
        if (strcmp(status->valuestring, "ok") == 0 && cJSON_IsString(action)) {
            JuliVida::GetInstance().AlAckCuerpo(action->valuestring, cJSON_IsTrue(completed));
        }
    }
    cJSON_Delete(root);
}

// ---------------------------------------------------------------------
//  Eventos de los sensores del cuerpo
// ---------------------------------------------------------------------
void EnlaceCuerpo::AlRecibirEvento(const std::string& evento, const std::string& donde) {
    ESP_LOGI(TAG, "<- evento %s (%s)", evento.c_str(), donde.c_str());
    {
        std::lock_guard<std::mutex> lock(mutex_estado_);
        ultimo_evento_ = evento + (donde.empty() ? "" : " " + donde);
        t_ultimo_evento_us_ = AhoraUs();
    }

    // Busca la reacción en la tabla (primero evento+lugar, luego solo evento)
    const ReaccionEvento* r = nullptr;
    for (auto& x : kReacciones) {
        if (evento == x.evento && (x.donde[0] == '\0' || donde == x.donde)) {
            r = &x;
            break;
        }
    }
    if (r == nullptr) return;
    std::string frase = r->frase;
    std::string para_ia = r->para_ia;
    std::string icono = r->icono;

    Application::GetInstance().Schedule([this, frase, para_ia, icono]() {
        auto& app = Application::GetInstance();
        auto& board = Board::GetInstance();
        // Despierta la pantalla si estaba en ahorro de energía.
        if (despertar_) despertar_();

        // Solo reacciona si Juli NO está conversando: no la interrumpimos.
        if (app.GetDeviceState() != kDeviceStateIdle) return;

        if (!frase.empty()) {
            board.GetDisplay()->SetChatMessage("assistant", frase.c_str());
        }
        // Tarjeta con ícono (p. ej. un corazón al dar la mano); después vuelve la cara.
        if (!icono.empty() && PantallaJuli::Instancia()) {
            PantallaJuli::Tarjeta t;
            t.tipo = "icono";
            t.icono = icono;
            t.segundos = 2;
            PantallaJuli::Instancia()->MostrarTarjeta(t);
        }
#if JULI_EVENTOS_A_LA_IA
        // EXPERIMENTAL: abre una conversación y le pasa el evento como texto.
        app.WakeWordInvoke(para_ia);
#endif
    });
}

void EnlaceCuerpo::AlRecibirEmocion(const std::string& emocion) {
    {
        // Anotamos que esta cara la pidió el cuerpo, para no devolvérsela.
        std::lock_guard<std::mutex> lock(mutex_estado_);
        emocion_del_cuerpo_ = emocion;
        t_emocion_del_cuerpo_us_ = AhoraUs();
    }
    Application::GetInstance().Schedule([emocion]() {
        Board::GetInstance().GetDisplay()->SetEmotion(emocion.c_str());
    });
}

// ---------------------------------------------------------------------
//  Cara de la pantalla -> gesto del cuerpo
// ---------------------------------------------------------------------
void EnlaceCuerpo::AlCambiarEmocion(const char* emocion) {
    if (emocion == nullptr) return;
    std::string e = emocion;
    bool cambio;
    {
        std::lock_guard<std::mutex> lock(mutex_estado_);
        cambio = (emocion_actual_ != e);
        emocion_actual_ = e;
    }
    if (cambio) {
        AvisarCambioEstado();                         // la nube publica el estado nuevo
        ReaccionesJuli::GetInstance().AlCambiarCara(e);   // risita, suspiro... si está callada
    }
    if (!iniciado_) return;

    // Solo las emociones del modelo (no "neutral" ni los iconos del sistema
    // como "link", "cancel", "cloud_off"...).
    if (!EstaEnLista(kEmocionesXiaozhi, e)) return;

    int64_t ahora = AhoraUs();
    {
        std::lock_guard<std::mutex> lock(mutex_estado_);
        // Anti-eco: si el cuerpo la pidió hace menos de 2 s, no se la devolvemos.
        if (e == emocion_del_cuerpo_ && ahora - t_emocion_del_cuerpo_us_ < 2000000) return;
        // Anti-repetición: la IA repite la misma emoción en cada frase.
        if (e == ultima_emocion_enviada_ && ahora - t_ultima_emocion_enviada_us_ < 4000000) return;
        ultima_emocion_enviada_ = e;
        t_ultima_emocion_enviada_us_ = ahora;
    }
    EnviarLinea("{\"cmd\":\"emotion\",\"name\":\"" + e + "\"}");
}

// Manda la emoción al cuerpo SIN los filtros (la pidió alguien de afuera).
void EnlaceCuerpo::EnviarEmocionDirecta(const std::string& e) {
    {
        std::lock_guard<std::mutex> lock(mutex_estado_);
        // Para que la pantalla no la vuelva a mandar al ponerla.
        ultima_emocion_enviada_ = e;
        t_ultima_emocion_enviada_us_ = AhoraUs();
    }
    EnviarLinea("{\"cmd\":\"emotion\",\"name\":\"" + e + "\"}");
}

bool EnlaceCuerpo::PedirGesto(const std::string& gesto) {
    if (!EstaEnLista(kGestosCuerpo, gesto) && gesto != "parar" && gesto != "stop" &&
        gesto != "wave" && gesto != "dance") {
        return false;
    }
    EnviarLinea("{\"cmd\":\"gesture\",\"action\":\"" + gesto + "\",\"speed\":50}");
    return true;
}

// ---------------------------------------------------------------------
//  Herramientas MCP: lo que la IA puede "hacer" con el cuerpo
// ---------------------------------------------------------------------
void EnlaceCuerpo::RegistrarHerramientasMcp() {
    auto& mcp = McpServer::GetInstance();

    mcp.AddTool(
        "self.robot.gesture",
        "Mueve el cuerpo del robot (brazos y cabeza) haciendo un gesto. Úsalo cuando el "
        "usuario pida un movimiento (\"salúdame\", \"baila\", \"choca esos cinco\") o para "
        "acompañar lo que dices. Gestos disponibles en action:\n"
        "saludo (saluda con el brazo), baile (baila), feliz, triste, sorpresa, "
        "pensando (mano en el mentón), timida, carino (abrazo), orgullosa, guino, "
        "enojada (de broma), confundida, dormida, chocala (choca los cinco, brazo derecho), "
        "chocala_izq, mano (da la mano), mareada, volando, aburrida, caricia, reposo (quieta), "
        "celebrar (festeja), animo (da ánimo), bostezo, te_extrano.",
        PropertyList({Property("action", kPropertyTypeString)}),
        [this](const PropertyList& props) -> ToolResult {
            std::string gesto = props["action"].value<std::string>();
            for (auto& c : gesto) c = (char)tolower((unsigned char)c);
            if (!PedirGesto(gesto)) {
                return std::unexpected("Gesto desconocido: " + gesto);
            }
            if (!CuerpoConectado()) {
                return std::string("Pedido enviado, pero el cuerpo no responde ahora mismo.");
            }
            return true;
        });

    mcp.AddTool(
        "self.robot.stop",
        "Detiene cualquier movimiento del cuerpo y lo deja quieto en reposo.",
        PropertyList(),
        [this](const PropertyList&) -> ToolResult {
            PedirGesto("parar");
            return true;
        });

    mcp.AddTool(
        "self.robot.get_body_status",
        "Dice si el cuerpo del robot está conectado, qué está haciendo y cuál fue el "
        "último sensor que se activó (toque, presión, levantar, sacudir, acercarse).",
        PropertyList(),
        [this](const PropertyList&) -> ToolResult {
            std::lock_guard<std::mutex> lock(mutex_estado_);
            std::string r = std::string("{\"connected\":") + (CuerpoConectado() ? "true" : "false") +
                            ",\"state\":\"" + estado_cuerpo_ + "\"";
            if (!ultimo_evento_.empty()) {
                int seg = (int)((AhoraUs() - t_ultimo_evento_us_) / 1000000);
                r += ",\"last_event\":\"" + ultimo_evento_ + "\",\"seconds_ago\":" +
                     std::to_string(seg);
            }
            if (!ultimo_ack_.empty()) r += ",\"last_ack\":\"" + ultimo_ack_ + "\"";
            r += "}";
            return r;
        });
}

// ---------------------------------------------------------------------
//  Órdenes que llegan de afuera (panel de robots, ajedrez)
// ---------------------------------------------------------------------
EnlaceCuerpo::Estado EnlaceCuerpo::LeerEstado() {
    std::lock_guard<std::mutex> lock(mutex_estado_);
    return Estado{estado_cuerpo_, gesto_actual_, emocion_actual_, CuerpoConectado()};
}

namespace {
// Solo letras minúsculas, números y "_": así un nombre raro no puede
// romper el JSON que mandamos por la UART.
bool NombreSeguro(const std::string& n) {
    if (n.empty() || n.size() > 24) return false;
    for (char c : n) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}
std::string Texto(const cJSON* root, const char* clave) {
    const cJSON* x = cJSON_GetObjectItem(root, clave);
    return cJSON_IsString(x) ? std::string(x->valuestring) : std::string();
}
}  // namespace

std::string EnlaceCuerpo::AplicarOrden(const std::string& json) {
    cJSON* root = cJSON_Parse(json.c_str());
    if (root == nullptr) return "JSON inválido";
    std::string error;
    std::string cmd = Texto(root, "cmd");

    if (cmd == "gesture") {
        // {"cmd":"gesture","action":"saludo"}
        std::string gesto = Texto(root, "action");
        if (!PedirGesto(gesto)) error = "gesto desconocido: " + gesto;

    } else if (cmd == "emotion") {
        // {"cmd":"emotion","name":"happy","say":"...","event":"capture"}
        std::string emo = Texto(root, "name");
        std::string frase = Texto(root, "say");
        if (emo != "neutral" && !EstaEnLista(kEmocionesXiaozhi, emo)) {
            error = "emoción desconocida: " + emo;
        } else {
            EnviarEmocionDirecta(emo);                    // el cuerpo hace el gesto
            {
                std::lock_guard<std::mutex> lock(mutex_estado_);
                emocion_del_cuerpo_ = emo;                // anti-eco al ponerla en pantalla
                t_emocion_del_cuerpo_us_ = AhoraUs();
            }
            Application::GetInstance().Schedule([this, emo, frase]() {
                auto& board = Board::GetInstance();
                if (despertar_) despertar_();
                board.GetDisplay()->SetEmotion(emo.c_str());
                // La frase ("say") se escribe en pantalla si Juli no está conversando.
                // [Pendiente] decirla en voz alta: Xiaozhi no tiene voz local.
                if (!frase.empty() &&
                    Application::GetInstance().GetDeviceState() == kDeviceStateIdle) {
                    board.GetDisplay()->SetChatMessage("assistant", frase.c_str());
                }
            });
        }

    } else if (cmd == "anim") {
        // {"cmd":"anim","name":"x","emotion":"happy","pasos":[[yaw,pitch,izq,der,ms,vib],...]}
        // Por la UART (máx. 120 caracteres) se parte en:
        //   {"anim":"x","emotion":"happy","n":N}  +  N x {"p":[...]}  +  {"go":1}
        // [Pendiente] el cuerpo v1 todavía no entiende "anim" (responde error).
        std::string nombre = Texto(root, "name");
        std::string emo = Texto(root, "emotion");
        const cJSON* pasos = cJSON_GetObjectItem(root, "pasos");
        int n = cJSON_IsArray(pasos) ? cJSON_GetArraySize(pasos) : 0;
        if (!NombreSeguro(nombre)) {
            error = "nombre de animación inválido";
        } else if (n <= 0 || n > 64) {
            error = "pasos: entre 1 y 64";
        } else if (!emo.empty() && emo != "neutral" && !EstaEnLista(kEmocionesXiaozhi, emo)) {
            error = "emoción desconocida: " + emo;
        } else {
            // Primero se revisan TODOS los pasos; si uno está mal, no se manda nada.
            std::vector<std::string> lineas;
            for (int i = 0; i < n && error.empty(); i++) {
                const cJSON* paso = cJSON_GetArrayItem(pasos, i);
                if (!cJSON_IsArray(paso) || cJSON_GetArraySize(paso) != 6) {
                    error = "paso " + std::to_string(i) + ": deben ser 6 valores";
                    break;
                }
                std::string l = "{\"p\":[";
                for (int k = 0; k < 6; k++) {
                    const cJSON* v = cJSON_GetArrayItem(paso, k);
                    if (k > 0) l += ",";
                    if (cJSON_IsNull(v)) {
                        l += "null";                      // null = mantener
                    } else if (cJSON_IsNumber(v)) {
                        l += std::to_string((int)v->valuedouble);
                    } else {
                        error = "paso " + std::to_string(i) + ": valor no numérico";
                        break;
                    }
                }
                lineas.push_back(l + "]}");
            }
            if (error.empty()) {
                std::string cab = "{\"anim\":\"" + nombre + "\"";
                if (!emo.empty()) cab += ",\"emotion\":\"" + emo + "\"";
                cab += ",\"n\":" + std::to_string(n) + "}";
                EnviarLinea(cab);
                for (auto& l : lineas) EnviarLinea(l);
                EnviarLinea("{\"go\":1}");
            }
        }

    } else if (cmd == "pantalla") {
        // {"cmd":"pantalla","tipo":"numero","valor":"2-1","titulo":"Ajedrez","segundos":8}
        if (PantallaJuli::Instancia() == nullptr) {
            error = "pantalla no lista";
        } else {
            error = PantallaJuli::Instancia()->AplicarOrdenJson(json);
        }

    } else {
        // Órdenes de la vida de Juli: modo, mensaje, te_extrano, pomodoro...
        error = JuliVida::GetInstance().AplicarOrden(json);
    }

    cJSON_Delete(root);
    if (!error.empty()) ESP_LOGW(TAG, "Orden rechazada: %s", error.c_str());
    return error;
}
