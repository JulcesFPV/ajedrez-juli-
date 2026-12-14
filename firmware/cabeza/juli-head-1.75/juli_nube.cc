// =====================================================================
//  juli_nube.cc  –  ver la explicación en juli_nube.h
// =====================================================================
#include "juli_nube.h"

#include <cstring>
#include <cJSON.h>
#include <esp_crt_bundle.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <esp_netif.h>

#include "enlace_cuerpo.h"
#include "juli_vida.h"
#include "settings.h"

#define TAG "JuliNube"

namespace {
constexpr char kNvs[] = "juli";                 // espacio NVS propio (Xiaozhi usa "mqtt")
constexpr char kClaveOculta[] = "••••••••";     // así la página no muestra la contraseña
constexpr int kEstadoCadaMs = 2000;             // panel: "estado cada 2 s"
constexpr int kMaxCuerpoHttp = 2048;

// Nombre de robot válido para usar en el tema MQTT: minúsculas, números, - y _.
bool RobotValido(const std::string& r) {
    if (r.empty() || r.size() > 32) return false;
    for (char c : r) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    return true;
}

// Escapa comillas y barras para meter un texto dentro de un JSON.
std::string EscaparJson(const std::string& s) {
    std::string r;
    for (char c : s) {
        if (c == '"' || c == '\\') r += '\\';
        if ((unsigned char)c >= 32) r += c;
    }
    return r;
}

std::string Str(const wifi_config::Values& v, const char* clave, bool& hay) {
    auto it = v.find(clave);
    hay = (it != v.end() && std::holds_alternative<std::string>(it->second));
    return hay ? std::get<std::string>(it->second) : std::string();
}
}  // namespace

// ---------------------------------------------------------------------
//  Configuración guardada en la NVS
// ---------------------------------------------------------------------
JuliNube::Config JuliNube::LeerConfig() {
    Settings s(kNvs, false);
    Config c;
    c.host = s.GetString("host");
    c.port = s.GetInt("port", 8883);
    c.usuario = s.GetString("user");
    c.clave = s.GetString("pass");
    c.robot = s.GetString("robot", "juli");
    c.nombre = s.GetString("nombre", "Juli");
    return c;
}

std::string JuliNube::RobotGuardado() {
    std::string r = LeerConfig().robot;
    return RobotValido(r) ? r : "juli";
}

// Sección "Robot Juli" de la página http://192.168.4.1 (configuración Wi-Fi).
wifi_config::Group JuliNube::GrupoPortal() {
    using namespace wifi_config;
    Group g;
    g.id = "juli";
    g.title = "Robot Juli";
    g.help = "Servidor MQTT privado (EMQX Serverless) para el panel de robots y el ajedrez. "
             "Deja el servidor vacío para no usar MQTT.";
    g.fields = {
        {.id = "robot", .label = "Id del robot", .help = "juli o papa (igual que en el ajedrez)",
         .required = true, .max_length = 32},
        {.id = "nombre", .label = "Nombre que se muestra", .max_length = 32},
        {.id = "host", .label = "Servidor MQTT",
         .help = "Connection Address de EMQX, p. ej. xxxxxxxx.ala.us-east-1.emqxsl.com",
         .max_length = 128, .clearable = true},
        {.id = "port", .type = FieldType::Integer, .label = "Puerto (TLS)", .min = 1, .max = 65535},
        {.id = "user", .label = "Usuario", .max_length = 64},
        {.id = "pass", .label = "Contraseña", .help = "Deja los puntitos para no cambiarla.",
         .max_length = 64, .clearable = true},
    };
    g.load = [] {
        Config c = LeerConfig();
        return Values{{"robot", c.robot},
                      {"nombre", c.nombre},
                      {"host", c.host},
                      {"port", (int32_t)c.port},
                      {"user", c.usuario},
                      {"pass", std::string(c.clave.empty() ? "" : kClaveOculta)}};
    };
    g.save = [](const Values& v) -> SaveResult {
        bool hay;
        std::string robot = Str(v, "robot", hay);
        if (hay && !RobotValido(robot)) {
            return {"robot", "Usa solo minúsculas, números, - o _ (por ejemplo juli o papa)."};
        }
        std::string host = Str(v, "host", hay);
        if (hay && (host.find("://") != std::string::npos || host.find('/') != std::string::npos)) {
            return {"host", "Escribe solo la dirección, sin mqtts:// ni barras."};
        }
        // Solo se guarda lo que vino en el formulario (lo que falta queda igual).
        Settings s(kNvs, true);
        for (const char* clave : {"robot", "nombre", "host", "user", "pass"}) {
            std::string valor = Str(v, clave, hay);
            if (!hay) continue;
            if (strcmp(clave, "pass") == 0 && valor == kClaveOculta) continue;  // no la cambió
            s.SetString(clave, valor);
        }
        auto it = v.find("port");
        if (it != v.end() && std::holds_alternative<int32_t>(it->second)) {
            s.SetInt("port", std::get<int32_t>(it->second));
        }
        return {};
    };
    return g;
}

// ---------------------------------------------------------------------
//  Arranque: esperar a tener IP en la red de la casa
// ---------------------------------------------------------------------
void JuliNube::Iniciar() {
    if (iniciado_) return;
    iniciado_ = true;
    cfg_ = LeerConfig();
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &JuliNube::AlTenerIp, this);

    // La cabeza avisa aquí cuando pasa algo en el cuerpo o cambia el estado.
    auto& enlace = EnlaceCuerpo::GetInstance();
    enlace.AlEventoDelCuerpo([this](const std::string& json) { PublicarEvento(json); });
    enlace.AlCambiarEstado([this]() {
        // Al cambiar algo se publica enseguida, pero no más de 4 veces por segundo
        // (lo que quede pendiente sale con el próximo estado de cada 2 s).
        if (esp_timer_get_time() - t_ultimo_estado_us_ > 250000) PublicarEstado();
    });
}

void JuliNube::AlTenerIp(void* arg, esp_event_base_t, int32_t, void*) {
    auto* self = static_cast<JuliNube*>(arg);
    if (self->en_marcha_) return;   // esp-mqtt ya se reconecta solo
    self->en_marcha_ = true;
    self->ArrancarHttp();
    self->ArrancarMqtt();
}

// ---------------------------------------------------------------------
//  MQTT
// ---------------------------------------------------------------------
std::string JuliNube::Tema(const char* sufijo) const {
    return "julirobot/v1/" + cfg_.robot + "/" + sufijo;
}

void JuliNube::ArrancarMqtt() {
    if (cfg_.host.empty()) {
        ESP_LOGI(TAG, "Sin servidor MQTT configurado: solo HTTP local");
        return;
    }
    if (!RobotValido(cfg_.robot)) {
        ESP_LOGE(TAG, "Id de robot inválido: %s", cfg_.robot.c_str());
        return;
    }

    // Guardamos los textos en miembros: esp-mqtt copia la config, pero así
    // los punteros de la última voluntad siguen vivos de todos modos.
    static std::string uri, tema_online, id_cliente;
    static const char kLwt[] = "{\"on\":false}";
    uri = "mqtts://" + cfg_.host + ":" + std::to_string(cfg_.port);
    tema_online = Tema("online");
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char sufijo[8];
    snprintf(sufijo, sizeof(sufijo), "%02x%02x", mac[4], mac[5]);
    id_cliente = "julirobot-" + cfg_.robot + "-" + sufijo;   // distinto al de Xiaozhi

    esp_mqtt_client_config_t c = {};
    c.broker.address.uri = uri.c_str();
    c.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;  // certificados públicos
    c.credentials.client_id = id_cliente.c_str();
    c.credentials.username = cfg_.usuario.c_str();
    c.credentials.authentication.password = cfg_.clave.c_str();
    c.session.keepalive = 30;
    c.session.last_will.topic = tema_online.c_str();     // si se corta: {"on":false}
    c.session.last_will.msg = kLwt;
    c.session.last_will.msg_len = sizeof(kLwt) - 1;
    c.session.last_will.qos = 1;
    c.session.last_will.retain = 1;
    c.network.reconnect_timeout_ms = 10000;
    c.buffer.size = 4096;                                 // la config de la vida pasa de 1 KB
    c.buffer.out_size = 4096;
    c.task.priority = 3;                                  // por debajo del audio

    mqtt_ = esp_mqtt_client_init(&c);
    if (mqtt_ == nullptr) {
        ESP_LOGE(TAG, "No se pudo crear el cliente MQTT");
        return;
    }
    esp_mqtt_client_register_event(mqtt_, MQTT_EVENT_ANY, &JuliNube::EventoMqtt, this);
    esp_mqtt_client_start(mqtt_);
    ESP_LOGI(TAG, "MQTT -> %s como %s", uri.c_str(), id_cliente.c_str());

    // Estado cada 2 s
    esp_timer_create_args_t a = {};
    a.callback = [](void* arg) { static_cast<JuliNube*>(arg)->PublicarEstado(); };
    a.arg = this;
    a.dispatch_method = ESP_TIMER_TASK;
    a.name = "juli_estado";
    esp_timer_create(&a, &temporizador_estado_);
    esp_timer_start_periodic(temporizador_estado_, kEstadoCadaMs * 1000);
}

void JuliNube::EventoMqtt(void* arg, esp_event_base_t, int32_t id, void* data) {
    auto* self = static_cast<JuliNube*>(arg);
    auto* ev = static_cast<esp_mqtt_event_handle_t>(data);
    switch (id) {
        case MQTT_EVENT_CONNECTED: {
            self->mqtt_conectado_ = true;
            ESP_LOGI(TAG, "MQTT conectado");
            std::string online = "{\"on\":true,\"nombre\":\"" + EscaparJson(self->cfg_.nombre) + "\"}";
            esp_mqtt_client_publish(self->mqtt_, self->Tema("online").c_str(), online.c_str(), 0, 1, 1);
            esp_mqtt_client_subscribe(self->mqtt_, self->Tema("orden").c_str(), 1);
            // Config de la vida (retenida: llega enseguida al suscribirse)
            esp_mqtt_client_subscribe(self->mqtt_, self->Tema("config").c_str(), 1);
            // Pruebas del colegio (retenido, PROTOCOLO-VIDA §9)
            esp_mqtt_client_subscribe(self->mqtt_, self->Tema("pruebas").c_str(), 1);
            self->ultimo_estado_json_.clear();
            self->PublicarEstado();
            break;
        }
        case MQTT_EVENT_DISCONNECTED:
            self->mqtt_conectado_ = false;
            ESP_LOGW(TAG, "MQTT desconectado (reintenta solo)");
            break;
        case MQTT_EVENT_DATA: {
            // Mensajes partidos en varios trozos no se esperan (son cortos): se ignoran.
            if (ev->current_data_offset != 0 || ev->data_len != ev->total_data_len) {
                ESP_LOGW(TAG, "Orden demasiado larga, ignorada");
                break;
            }
            std::string tema(ev->topic, ev->topic_len);
            std::string json(ev->data, ev->data_len);
            if (tema == self->Tema("config")) {
                ESP_LOGI(TAG, "config <- %d bytes", (int)json.size());
                if (!json.empty()) JuliVida::GetInstance().AplicarConfig(json, true);
                break;
            }
            if (tema == self->Tema("pruebas")) {
                ESP_LOGI(TAG, "pruebas <- %d bytes", (int)json.size());
                if (!json.empty()) JuliVida::GetInstance().AplicarPruebas(json);
                break;
            }
            if (tema != self->Tema("orden")) break;
            ESP_LOGI(TAG, "orden <- %s", json.c_str());
            EnlaceCuerpo::GetInstance().AplicarOrden(json);
            break;
        }
        case MQTT_EVENT_ERROR:
            if (ev->error_handle &&
                ev->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
                ESP_LOGE(TAG, "El servidor rechazó la conexión (¿usuario o contraseña?)");
            }
            break;
        default:
            break;
    }
}

void JuliNube::PublicarEstado() {
    if (mqtt_ == nullptr || !mqtt_conectado_) return;
    auto e = EnlaceCuerpo::GetInstance().LeerEstado();
    std::string cuerpo_json = std::string("\"state\":\"") + EscaparJson(e.state) +
                              "\",\"gesture\":\"" + EscaparJson(e.gesture) +
                              "\",\"emotion\":\"" + EscaparJson(e.emotion) +
                              "\",\"cuerpo\":" + (e.cuerpo ? "true" : "false") +
                              JuliVida::GetInstance().FragmentoEstado();   // modo, fase, ánimo...
    int64_t ahora = esp_timer_get_time();
    // Si no cambió nada y no pasaron 2 s, no hace falta repetirlo.
    if (cuerpo_json == ultimo_estado_json_ && ahora - t_ultimo_estado_us_ < kEstadoCadaMs * 900LL) {
        return;
    }
    ultimo_estado_json_ = cuerpo_json;
    t_ultimo_estado_us_ = ahora;
    std::string j = "{\"hb\":" + std::to_string(++contador_) + "," + cuerpo_json + "}";
    esp_mqtt_client_publish(mqtt_, Tema("estado").c_str(), j.c_str(), 0, 0, 1);
}

void JuliNube::PublicarEvento(const std::string& json) {
    Publicar("evento", json, 1, false);
}

bool JuliNube::Publicar(const char* sufijo, const std::string& json, int qos, bool retenido) {
    if (mqtt_ == nullptr || !mqtt_conectado_) return false;
    return esp_mqtt_client_publish(mqtt_, Tema(sufijo).c_str(), json.c_str(), json.size(), qos,
                                   retenido ? 1 : 0) >= 0;
}

bool JuliNube::PublicarEnRobot(const std::string& robot, const char* sufijo,
                               const std::string& json) {
    if (mqtt_ == nullptr || !mqtt_conectado_ || !RobotValido(robot)) return false;
    std::string tema = "julirobot/v1/" + robot + "/" + sufijo;
    return esp_mqtt_client_publish(mqtt_, tema.c_str(), json.c_str(), json.size(), 1, 0) >= 0;
}

// ---------------------------------------------------------------------
//  HTTP local: POST /juli (app de ajedrez en la misma red Wi-Fi)
// ---------------------------------------------------------------------
void JuliNube::ArrancarHttp() {
    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.server_port = 80;
    c.ctrl_port = 32770;          // distinto del de la página de configuración
    c.task_priority = 3;
    c.stack_size = 6144;
    if (httpd_start(&http_, &c) != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo abrir el servidor HTTP");
        http_ = nullptr;
        return;
    }
    httpd_uri_t post = {};
    post.uri = "/juli";
    post.method = HTTP_POST;
    post.handler = &JuliNube::PostJuli;
    httpd_register_uri_handler(http_, &post);
    httpd_uri_t opt = {};
    opt.uri = "/juli";
    opt.method = HTTP_OPTIONS;
    opt.handler = &JuliNube::OptionsJuli;
    httpd_register_uri_handler(http_, &opt);

    esp_netif_ip_info_t ip = {};
    esp_netif_get_ip_info(esp_netif_get_handle_from_ifkey("WIFI_STA_DEF"), &ip);
    ESP_LOGI(TAG, "HTTP listo: POST http://" IPSTR "/juli", IP2STR(&ip.ip));
}

static void CabecerasCors(httpd_req_t* req) {
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "POST, OPTIONS");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type");
}

esp_err_t JuliNube::OptionsJuli(httpd_req_t* req) {
    CabecerasCors(req);
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, nullptr, 0);
}

esp_err_t JuliNube::PostJuli(httpd_req_t* req) {
    CabecerasCors(req);
    if (req->content_len <= 0 || req->content_len > kMaxCuerpoHttp) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, "cuerpo vacío o demasiado largo");
    }
    std::string cuerpo(req->content_len, '\0');
    size_t leidos = 0;
    while (leidos < cuerpo.size()) {
        int n = httpd_req_recv(req, &cuerpo[leidos], cuerpo.size() - leidos);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (n <= 0) return ESP_FAIL;
        leidos += n;
    }
    ESP_LOGI(TAG, "POST /juli <- %s", cuerpo.c_str());
    std::string error = EnlaceCuerpo::GetInstance().AplicarOrden(cuerpo);
    if (!error.empty()) {
        httpd_resp_set_status(req, "400 Bad Request");
        return httpd_resp_sendstr(req, error.c_str());
    }
    return httpd_resp_sendstr(req, "ok");
}
