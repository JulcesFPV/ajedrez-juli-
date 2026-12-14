// =====================================================================
//  juli_vida.cc  –  ver la explicación en juli_vida.h
//
//  Regla para no trabarse: todo se decide con el candado m_ puesto, pero
//  lo que "sale" (UART, MQTT, pantalla, sonido, voz) se anota en salidas_
//  y se ejecuta después, ya sin el candado (Vaciar). Así nunca esperamos
//  a otra tarea mientras tenemos el candado.
// =====================================================================
#include "juli_vida.h"

#include <algorithm>
#include <cJSON.h>
#include <cstring>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "application.h"
#include "board.h"
#include "display.h"
#include "enlace_cuerpo.h"
#include "juli_nube.h"
#include "mcp_server.h"
#include "pantalla_juli.h"
#include "reacciones_juli.h"
#include "settings.h"
#include "sonidos_juli.h"

#define TAG "JuliVida"

namespace {

constexpr char kZonaChile[] = "<-04>4<-03>,M9.1.6/24,M4.1.6/24";   // America/Santiago
constexpr char kNvsVida[] = "juli_vida";
constexpr char kNvsMem[] = "juli_mem";
constexpr int kMaxNotas = 30;
constexpr int kMaxLargoNota = 100;
constexpr int kMaxPruebas = 16;          // cabe en un texto de NVS (< 4000 bytes)
constexpr int kHoraAvisoTarde = 19 * 60;    // si no avisó en el estudio, avisa a las 19:00
constexpr int kMaxMensajes = 3;
constexpr int kMaxLargoMensaje = 200;
constexpr int kMaxRecordatorios = 10;
constexpr int kMaxCola = 4;
constexpr const char* kDias[] = {"domingo", "lunes", "martes", "miércoles",
                                 "jueves", "viernes", "sábado"};

// Segundos desde que arrancó el ESP32 (no salta si cambia la hora).
int64_t Seg() { return esp_timer_get_time() / 1000000; }

// "07:30" -> 450 minutos. -1 si está mal escrito.
int ParseHora(const char* s) {
    int h, m;
    if (s == nullptr || sscanf(s, "%d:%d", &h, &m) != 2) return -1;
    if (h < 0 || h > 23 || m < 0 || m > 59) return -1;
    return h * 60 + m;
}

// "03-01" -> 301. -1 si está mal escrito.
int ParseMmDd(const char* s) {
    int mes, dia;
    if (s == nullptr || sscanf(s, "%d-%d", &mes, &dia) != 2) return -1;
    if (mes < 1 || mes > 12 || dia < 1 || dia > 31) return -1;
    return mes * 100 + dia;
}

// "2026-12-14" -> struct tm a mediodía. false si está mal escrito.
bool ParseFecha(const std::string& s, struct tm& t) {
    int a, m, d;
    if (sscanf(s.c_str(), "%d-%d-%d", &a, &m, &d) != 3) return false;
    if (a < 2024 || a > 2100 || m < 1 || m > 12 || d < 1 || d > 31) return false;
    t = {};
    t.tm_year = a - 1900;
    t.tm_mon = m - 1;
    t.tm_mday = d;
    t.tm_hour = 12;
    t.tm_isdst = -1;
    mktime(&t);    // completa el día de la semana
    return true;
}

std::string Fecha(const struct tm& t) {
    char b[16];
    strftime(b, sizeof(b), "%Y-%m-%d", &t);
    return b;
}

// Letras de días "LMXJVSD" -> bits (0 = lunes)
uint8_t ParseDias(const char* s) {
    if (s == nullptr) return 0x7f;
    const char* letras = "LMXJVSD";
    uint8_t r = 0;
    for (const char* c = s; *c; c++) {
        const char* p = strchr(letras, toupper((unsigned char)*c));
        if (p) r |= 1 << (p - letras);
    }
    return r;
}
int BitDia(const struct tm& t) { return (t.tm_wday + 6) % 7; }   // lunes = 0

std::string Texto(const cJSON* o, const char* k, const char* def = "") {
    const cJSON* x = cJSON_GetObjectItem(o, k);
    return cJSON_IsString(x) ? std::string(x->valuestring) : std::string(def);
}
int Entero(const cJSON* o, const char* k, int def) {
    const cJSON* x = cJSON_GetObjectItem(o, k);
    return cJSON_IsNumber(x) ? (int)x->valuedouble : def;
}

std::string Escapar(const std::string& s) {
    std::string r;
    for (char c : s) {
        if (c == '"' || c == '\\') r += '\\';
        if ((unsigned char)c >= 32) r += c;
    }
    return r;
}

std::string Minusculas(std::string s) {
    for (auto& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

// Nombre corto y seguro ("papa", "juli") para meterlo en un tema MQTT.
bool NombreRobot(const std::string& n) {
    if (n.empty() || n.size() > 32) return false;
    for (char c : n) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    return true;
}

std::string Num(int64_t v) { return std::to_string(v); }

// Corta un texto UTF-8 a lo más n bytes sin partir una letra con tilde.
std::string Cortar(const std::string& s, size_t n) {
    if (s.size() <= n) return s;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) n--;
    return s.substr(0, n);
}

}  // namespace

// =====================================================================
//  Arranque
// =====================================================================
void JuliVida::Iniciar() {
    if (iniciado_) return;
    iniciado_ = true;

    // Zona horaria de Chile (con horario de verano). Xiaozhi pone la hora
    // UTC al conectarse; con esto localtime() ya da la hora de Chile.
    setenv("TZ", kZonaChile, 1);
    tzset();

    robot_ = JuliNube::RobotGuardado();
    CargarNvs();
    xTaskCreate([](void* arg) { static_cast<JuliVida*>(arg)->Tarea(); }, "juli_vida", 6144,
                this, 2, nullptr);
    ESP_LOGI(TAG, "Vida de Juli lista (robot %s, pareja %s)", robot_.c_str(),
             cfg_.pareja.c_str());
}

void JuliVida::Tarea() {
    vTaskDelay(pdMS_TO_TICKS(3000));    // que la pantalla y el cuerpo arranquen primero
    while (true) {
        // La pantalla se consulta antes de tomar el candado (tiene el suyo).
        auto* p = PantallaJuli::Instancia();
        bool hay_tarjeta = p ? p->HayTarjeta() : true;
        {
            std::lock_guard<std::recursive_mutex> l(m_);
            TickPomodoro(time(nullptr), hay_tarjeta);
            Tick();
        }
        Vaciar();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void JuliVida::Vaciar() {
    std::vector<std::function<void()>> s;
    {
        std::lock_guard<std::recursive_mutex> l(m_);
        s.swap(salidas_);
    }
    for (auto& f : s) f();
}

// =====================================================================
//  Cada 1 s
// =====================================================================
void JuliVida::Tick() {
    int64_t s = Seg();
    time_t ahora = time(nullptr);

    // Reloj de vida cada 30 s (y la primera vez enseguida)
    if (fase_.empty() || s - t_ultimo_reloj_ >= 30) {
        t_ultimo_reloj_ = s;
        Reloj(ahora);
    }

    auto& app = Application::GetInstance();
    bool libre = app.GetDeviceState() == kDeviceStateIdle;

    // Lo que Juli tiene que decir, de a uno, cuando no está conversando.
    if (!cola_habla_.empty() && libre && s - t_ultimo_habla_ >= 8) {
        std::string texto = cola_habla_.front();
        cola_habla_.erase(cola_habla_.begin());
        t_ultimo_habla_ = s;
        Salida([texto]() { Application::GetInstance().WakeWordInvoke(texto); });
    }

    // Mensajes de la pareja: despierta, sin foco, sin conversar.
    if (!mensajes_.empty() && libre && cola_habla_.empty() && fase_ != "dormida" &&
        pomo_tipo_ != "foco" && fase_ != "estudio" && s - t_ultima_entrega_ >= 20) {
        t_ultima_entrega_ = s;
        EntregarMensaje();
    }

    // Guardar el ánimo cada 10 min (la NVS se gasta si se escribe mucho)
    if (animo_cambio_ && s - t_guardar_animo_ >= 600) {
        t_guardar_animo_ = s;
        animo_cambio_ = false;
        GuardarAnimo();
    }
}

// =====================================================================
//  Cada 30 s: modo, fase, rutinas, recordatorios, ánimo
// =====================================================================
bool JuliVida::HoraValida(time_t t) {
    struct tm x;
    localtime_r(&t, &x);
    return x.tm_year + 1900 >= 2025;
}

std::string JuliVida::ModoCalendario(const struct tm& t) const {
    int mmdd = (t.tm_mon + 1) * 100 + t.tm_mday;
    int a = cfg_.clases_desde, b = cfg_.clases_hasta;
    bool en_clases = a <= b ? (mmdd >= a && mmdd <= b) : (mmdd >= a || mmdd <= b);
    bool semana = t.tm_wday >= 1 && t.tm_wday <= 5;
    return en_clases && semana ? "estudio" : "mascota";
}

// El modo a mano (de la config o de la orden "modo"), el que sea más nuevo.
void JuliVida::ModoEfectivo(std::string& modo, std::string& fecha, int64_t& ts) const {
    if (!cambio_modo_.empty() && cambio_ts_ > cfg_.ts) {
        modo = cambio_modo_;
        fecha = cambio_fecha_;
        ts = cambio_ts_;
    } else {
        modo = cfg_.modo;
        fecha = cfg_.modo_fecha;
        ts = cfg_.ts;
    }
}

// Modo de un día cualquiera, respetando el cambio a mano mientras el
// calendario siga dando lo mismo que el día en que se cambió.
std::string JuliVida::ModoPara(const struct tm& t) const {
    std::string modo, fecha;
    int64_t ts;
    ModoEfectivo(modo, fecha, ts);
    std::string cal = ModoCalendario(t);
    if (modo != "mascota" && modo != "estudio") return cal;
    if (fecha.empty()) return modo;
    struct tm f;
    if (!ParseFecha(fecha, f)) return modo;
    return cal == ModoCalendario(f) ? modo : cal;
}

const JuliVida::Perfil& JuliVida::PerfilDe(const std::string& modo) const {
    return modo == "estudio" ? cfg_.estudio : cfg_.mascota;
}

std::string JuliVida::FaseBase(const struct tm& t) {
    const Perfil& hoy = PerfilDe(modo_hoy_);
    struct tm manana = t;
    manana.tm_mday += 1;
    manana.tm_hour = 12;
    mktime(&manana);
    const Perfil& sig = PerfilDe(ModoPara(manana));   // la hora de dormir es la del día siguiente
    int m = t.tm_hour * 60 + t.tm_min;
    int d = hoy.despierta, n = sig.duerme;
    bool dormida = d < n ? (m < d || m >= n) : (m >= n && m < d);
    if (dormida) return "dormida";
    if (modo_hoy_ == "estudio" && hoy.estudio_ini >= 0 && m >= hoy.estudio_ini &&
        m < hoy.estudio_fin) {
        return "estudio";
    }
    return "despierta";
}

void JuliVida::Reloj(time_t ahora) {
    int64_t s = Seg();
    bool valida = HoraValida(ahora);
    struct tm t;
    localtime_r(&ahora, &t);
    std::string antes = fase_base_;

    if (!valida) {
        // Sin hora: Mascota y despierta, sin rutinas ni recordatorios.
        modo_hoy_ = "mascota";
        fase_base_ = "despierta";
    } else {
        int dia = (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
        if (dia != dia_) {
            if (dia_ != 0) pomos_hoy_ = 0;   // día nuevo
            dia_ = dia;
            LimpiarPruebas();
        }
        // Modo del día. Si el cambio a mano ya no corresponde, vuelve al calendario.
        std::string modo, fecha;
        int64_t ts;
        ModoEfectivo(modo, fecha, ts);
        modo_hoy_ = ModoPara(t);
        if ((modo == "mascota" || modo == "estudio") && !fecha.empty() && modo_hoy_ != modo) {
            ESP_LOGI(TAG, "El calendario cambió: el modo a mano termina");
            cambio_modo_ = "auto";
            cambio_fecha_.clear();
            cambio_ts_ = std::max<int64_t>((int64_t)ahora, cfg_.ts + 1);
            GuardarCambioModo();
        }
        fase_base_ = FaseBase(t);
    }

    // ---- Transiciones ----
    if (antes.empty()) {
        // Recién encendida: se pone en su fase sin hacer las rutinas.
        if (fase_base_ == "dormida") energia_ = 100;
    } else if (antes == "dormida" && fase_base_ != "dormida") {
        Despertar();
    } else if (antes != "dormida" && fase_base_ == "dormida") {
        Dormir();
    } else if (antes == "despierta" && fase_base_ == "estudio" && pomo_tipo_.empty()) {
        // Empieza el horario de estudio: ofrece un pomodoro (y repasar si
        // tiene pruebas en los próximos 3 días)
        std::string prox = PruebasProximas(1, 3, true);
        if (prox.empty()) {
            Hablar("Empieza el horario de estudio. Ofrécele a Julieta, en una frase corta y "
                   "tranquila, hacer un pomodoro de " + Num(cfg_.foco) + " minutos para la tarea.");
        } else {
            Hablar("Empieza el horario de estudio. Julieta tiene pronto: " + prox +
                   ". En dos frases cortas y tranquilas, recuérdaselo y ofrécele repasar con un "
                   "pomodoro de " + Num(cfg_.foco) + " minutos.");
        }
    }

    if (valida) {
        // 15 min antes de dormir: bostezo cada 5 min
        if (fase_base_ != "dormida") {
            struct tm manana = t;
            manana.tm_mday += 1;
            manana.tm_hour = 12;
            mktime(&manana);
            int duerme = PerfilDe(ModoPara(manana)).duerme;
            int m = t.tm_hour * 60 + t.tm_min;
            int falta = (duerme - m + 1440) % 1440;
            int64_t min_abs = (int64_t)ahora / 60;
            if (falta > 0 && falta <= 15 && falta % 5 == 0 && ultimo_bostezo_min_ != min_abs &&
                pomo_tipo_ != "foco") {
                ultimo_bostezo_min_ = min_abs;
                Gesto("bostezo");
                Sonido(sonidos_juli::Bostezo);
                if (falta == 15) {
                    Hablar("Dile a Julieta, con tus palabras y en una frase, que ya te está "
                           "dando sueño y que en un rato te vas a dormir.");
                } else {
                    Frase("Uaaah... ya me está dando sueño.");
                }
            }
        }
        RevisarRecordatorios(ahora, t);
        RevisarPruebasTarde(t);
    }

    // ---- Ánimo ----
    bool dormida = fase_base_ == "dormida";
    if (dormida) {
        if (energia_ != 100) SumarEnergia(100);          // durmiendo se recarga
        t_ultimo_cansancio_ = s;
        t_ultimo_bajon_ = s;
    } else {
        if (s - std::max(t_ultima_interaccion_, t_ultimo_bajon_) >= 600) {
            t_ultimo_bajon_ = s;
            SumarAlegria(-1);                            // 10 min sin nadie
        }
        if (s - t_ultimo_cansancio_ >= 900) {
            t_ultimo_cansancio_ = s;
            SumarEnergia(-1);                            // 15 min despierta
        }
    }

    // ---- Fase final y salidas ----
    fase_ = !pomo_tipo_.empty() ? (pomo_tipo_ == "foco" ? "pomodoro" : "pausa") : fase_base_;
    EnviarModo(false);
    ActualizarCorazonYCara(false);
}

// =====================================================================
//  Salidas
// =====================================================================
void JuliVida::Cuerpo(const std::string& linea) {
    Salida([linea]() { EnlaceCuerpo::GetInstance().EnviarJson(linea); });
}

void JuliVida::Gesto(const char* gesto) {
    std::string g = gesto;
    Salida([g]() { EnlaceCuerpo::GetInstance().PedirGesto(g); });
}

void JuliVida::Sonido(std::string_view ogg) {
    if (!cfg_.sonidos) return;
    Salida([ogg]() {
        Application::GetInstance().Schedule([ogg]() { Application::GetInstance().PlaySound(ogg); });
    });
}

// Juli "habla sola": le pasamos a la IA un aviso como si la hubieran
// llamado por su nombre. La IA lo dice con sus palabras.
void JuliVida::Hablar(const std::string& instruccion) {
    if ((int)cola_habla_.size() >= kMaxCola) cola_habla_.erase(cola_habla_.begin());
    cola_habla_.push_back("[aviso] " + instruccion);
}

void JuliVida::Frase(const std::string& texto) {
    Salida([texto]() {
        Application::GetInstance().Schedule([texto]() {
            if (Application::GetInstance().GetDeviceState() == kDeviceStateIdle) {
                Board::GetInstance().GetDisplay()->SetChatMessage("assistant", texto.c_str());
            }
        });
    });
}

void JuliVida::Evento(const std::string& json) {
    Salida([json]() { JuliNube::GetInstance().PublicarEvento(json); });
}

void JuliVida::MostrarIcono(const char* icono, const std::string& texto, int segundos) {
    PantallaJuli::Tarjeta t;
    t.tipo = "icono";
    t.icono = icono;
    t.texto = texto;
    t.segundos = segundos;
    Salida([t]() {
        if (PantallaJuli::Instancia()) PantallaJuli::Instancia()->MostrarTarjeta(t);
    });
}

void JuliVida::MostrarTexto(const std::string& titulo, const std::string& texto, int segundos) {
    PantallaJuli::Tarjeta t;
    t.tipo = "texto";
    t.titulo = titulo;
    t.texto = texto;
    t.segundos = segundos;
    Salida([t]() {
        if (PantallaJuli::Instancia()) PantallaJuli::Instancia()->MostrarTarjeta(t);
    });
}

std::string JuliVida::ModoCuerpoDeseado() const {
    if (fase_ == "dormida") return "noche";
    if (fase_ == "pomodoro" || fase_ == "estudio") return "foco";
    return modo_hoy_;
}

void JuliVida::EnviarModo(bool forzar) {
    std::string m = ModoCuerpoDeseado();
    if (!forzar && m == modo_cuerpo_enviado_) return;
    modo_cuerpo_enviado_ = m;
    t_modo_enviado_ = Seg();
    int aburre = PerfilDe(modo_hoy_).aburre * 60;
    Cuerpo("{\"cmd\":\"modo\",\"v\":\"" + m + "\",\"aburre\":" + Num(aburre) + "}");
}

void JuliVida::ActualizarCorazonYCara(bool forzar) {
    bool dormida = fase_ == "dormida";
    // Corazón LED (de noche lo maneja el cuerpo: respira azul tenue)
    if (!dormida) {
        std::string c;
        if (energia_ < 25) {
            c = "{\"cmd\":\"corazon\",\"m\":\"respira\",\"c\":\"" +
                std::string(alegria_ < 30 ? "3060ff" : "ff3060") + "\",\"b\":" +
                Num(30 + alegria_ / 2) + "}";
        } else {
            c = "{\"cmd\":\"corazon\",\"m\":\"latido\",\"c\":\"" +
                std::string(alegria_ < 30 ? "3060ff" : "ff3060") + "\",\"bpm\":" +
                Num(50 + alegria_ / 2) + ",\"b\":" + Num(30 + alegria_ / 2) + "}";
        }
        if (forzar || c != corazon_enviado_) {
            corazon_enviado_ = c;
            Cuerpo(c);
        }
    } else {
        corazon_enviado_.clear();     // al despertar se vuelve a mandar
    }
    // Cara de reposo
    std::string cara = dormida ? "sleepy" : alegria_ >= 70 ? "happy" : alegria_ >= 30 ? "neutral" : "sad";
    if (forzar || cara != cara_reposo_) {
        cara_reposo_ = cara;
        Salida([cara]() {
            if (PantallaJuli::Instancia()) PantallaJuli::Instancia()->PonerCaraReposo(cara.c_str());
        });
    }
}

// =====================================================================
//  Rutinas del día
// =====================================================================
void JuliVida::Despertar() {
    ESP_LOGI(TAG, "Rutina: despierta (%s)", modo_hoy_.c_str());
    SumarEnergia(100);
    fase_ = fase_base_;
    EnviarModo(true);
    Gesto("despertar");
    Evento("{\"event\":\"RUTINA\",\"que\":\"despierta\"}");
    saludo_pendiente_ = true;
}

void JuliVida::Dormir() {
    ESP_LOGI(TAG, "Rutina: duerme");
    if (!pomo_tipo_.empty()) PararPomodoro(true);
    cola_habla_.clear();
    // La cara pasa sola a "sleepy" (cara de reposo de noche) y el cuerpo
    // recibe el modo noche al final del reloj.
    Sonido(sonidos_juli::Ronquido);
    Evento("{\"event\":\"RUTINA\",\"que\":\"duerme\"}");
    saludo_pendiente_ = false;
}

// Primer encuentro del día: buenos días + preguntar por las notas de hoy.
void JuliVida::Saludo(bool hablar) {
    saludo_pendiente_ = false;
    Evento("{\"event\":\"RUTINA\",\"que\":\"saludo\"}");
    if (!hablar) return;
    std::string hoy = Hoy();
    std::string pendientes;
    for (auto& n : notas_) {
        if (!n.p.empty() && n.p <= hoy && !n.preguntada) {
            if (!pendientes.empty()) pendientes += "; ";
            pendientes += n.t;
            n.preguntada = true;
        }
    }
    if (!pendientes.empty()) GuardarNotas();
    // Pruebas del colegio: las de hoy (suerte) y las pasadas sin preguntar
    std::string hoy_pr, pasadas;
    bool cambio_pr = false;
    for (auto& p : pruebas_) {
        int d = DiasHasta(hoy, p.f);
        if (d == 0 && p.av != hoy) {
            if (!hoy_pr.empty()) hoy_pr += "; ";
            hoy_pr += Describir(p);
            p.av = hoy;
            cambio_pr = true;
        } else if (d < 0 && d >= -3 && !p.q) {
            if (!pasadas.empty()) pasadas += "; ";
            pasadas += Describir(p);
            p.q = true;
            cambio_pr = true;
        }
    }
    if (cambio_pr) GuardarPruebas();
    std::string instr = "Es la primera vez que ves a Julieta hoy. Dale los buenos días con cariño, en una frase";
    if (!pendientes.empty()) instr += ", y pregúntale cómo le fue en esto que anotaste: " + pendientes;
    if (!hoy_pr.empty()) instr += ". Hoy tiene esto en el colegio: " + hoy_pr + ". Deséale suerte y dale ánimo";
    if (!pasadas.empty()) instr += ". Pregúntale cómo le fue en: " + pasadas;
    if (!te_extrano_noche_.empty()) {
        instr += ". Cuéntale también que " + Nombre(te_extrano_noche_) +
                 " te mandó un «te extraño» anoche mientras dormías";
        te_extrano_noche_.clear();
    }
    Hablar(instr + ".");
}

void JuliVida::DecirRecordatorio(const Recordatorio& r) {
    ESP_LOGI(TAG, "Recordatorio %d: %s", r.id, r.txt.c_str());
    Hablar("Recuérdale a Julieta, con tus palabras y en una frase: " + r.txt);
    Gesto("saludo");
    Sonido(sonidos_juli::Campanita);
    MostrarTexto("Recordatorio", r.txt, 10);
    Evento("{\"event\":\"RECORDATORIO\",\"id\":" + Num(r.id) + "}");
}

void JuliVida::RevisarRecordatorios(time_t ahora, const struct tm& t) {
    int64_t min_abs = (int64_t)ahora / 60;
    // Revisa cada minuto desde la última vez (máx. 5, por si se atrasó)
    int64_t desde = ultimo_min_revisado_ < 0 ? min_abs : std::max(ultimo_min_revisado_ + 1, min_abs - 4);
    ultimo_min_revisado_ = min_abs;
    if (fase_base_ == "dormida") return;     // de noche nunca
    bool estudio = modo_hoy_ == "estudio";
    for (int64_t ma = desde; ma <= min_abs; ma++) {
        time_t tt = (time_t)(ma * 60);
        struct tm x;
        localtime_r(&tt, &x);
        int m = x.tm_hour * 60 + x.tm_min;
        for (auto& r : cfg_.recordatorios) {
            if (!r.on || r.ultimo_min == ma) continue;
            if (!(r.dias & (1 << BitDia(x)))) continue;
            if (estudio ? !r.en_estudio : !r.en_mascota) continue;
            bool toca = r.hora >= 0 ? (m == r.hora)
                                    : (r.cada > 0 && m >= r.desde && m <= r.hasta &&
                                       (m - r.desde) % r.cada == 0);
            if (!toca) continue;
            r.ultimo_min = ma;
            if (pomo_tipo_ == "foco") {
                // En mitad de un pomodoro: se corre al final del foco
                if (std::find(recordatorios_diferidos_.begin(), recordatorios_diferidos_.end(),
                              r.id) == recordatorios_diferidos_.end()) {
                    recordatorios_diferidos_.push_back(r.id);
                }
            } else {
                DecirRecordatorio(r);
            }
        }
    }
}

// =====================================================================
//  Pomodoro
// =====================================================================
void JuliVida::MostrarTemporizador(time_t ahora) {
    PantallaJuli::Tarjeta t;
    t.tipo = "temporizador";
    t.titulo = pomo_tipo_ == "foco" ? "Pomodoro" : "Pausa";
    t.texto = pomo_tipo_ == "foco" ? "¡A concentrarse!" : "A descansar un poco";
    t.segundos = std::max<int>(1, (int)(pomo_fin_ - ahora));
    t.sonido = false;                  // la campanita la pone el pomodoro
    Salida([t]() {
        if (PantallaJuli::Instancia()) PantallaJuli::Instancia()->MostrarTarjeta(t);
    });
}

void JuliVida::IniciarPomodoro(int foco, int pausa) {
    time_t ahora = time(nullptr);
    pomo_foco_ = foco > 0 ? foco : cfg_.foco;
    pomo_pausa_ = pausa > 0 ? pausa : cfg_.pausa;
    pomo_tipo_ = "foco";
    pomo_ini_ = ahora;
    pomo_fin_ = ahora + pomo_foco_ * 60;
    pomo_mitad_ = false;
    fase_ = "pomodoro";
    ESP_LOGI(TAG, "Pomodoro: foco %d min, pausa %d min", pomo_foco_, pomo_pausa_);
    MostrarTemporizador(ahora);
    EnviarModo(false);
}

void JuliVida::PararPomodoro(bool avisar) {
    if (pomo_tipo_.empty()) return;
    pomo_tipo_.clear();
    fase_ = fase_base_;
    if (avisar) Evento("{\"event\":\"POMODORO\",\"fase\":\"parado\",\"n\":" + Num(pomos_hoy_) + "}");
    Salida([]() {
        if (PantallaJuli::Instancia()) PantallaJuli::Instancia()->VolverALaCara();
    });
    EnviarModo(false);
    // Los recordatorios que esperaban, ahora
    for (int id : recordatorios_diferidos_) {
        for (auto& r : cfg_.recordatorios) {
            if (r.id == id) DecirRecordatorio(r);
        }
    }
    recordatorios_diferidos_.clear();
}

void JuliVida::TickPomodoro(time_t ahora, bool hay_tarjeta) {
    if (pomo_tipo_.empty()) return;
    int64_t s = Seg();

    // A la mitad del foco: un ánimo cortito
    if (pomo_tipo_ == "foco" && !pomo_mitad_ && ahora >= pomo_ini_ + (pomo_fin_ - pomo_ini_) / 2) {
        pomo_mitad_ = true;
        Gesto("animo");
        Frase("¡Vas en la mitad! Sigue así.");
    }

    if (ahora >= pomo_fin_) {
        if (pomo_tipo_ == "foco") {
            // Terminó el foco: celebrar y pasar a la pausa
            pomos_hoy_++;
            SumarAlegria(3);
            Sonido(sonidos_juli::Celebrar);
            Gesto("celebrar");
            Evento("{\"event\":\"POMODORO\",\"fase\":\"fin_foco\",\"n\":" + Num(pomos_hoy_) + "}");
            Hablar("Julieta terminó un pomodoro de concentración (van " + Num(pomos_hoy_) +
                   " hoy). Felicítala en una frase y dile que ahora toca una pausa de " +
                   Num(pomo_pausa_) + " minutos.");
            pomo_tipo_ = "pausa";
            pomo_ini_ = ahora;
            pomo_fin_ = ahora + pomo_pausa_ * 60;
            fase_ = "pausa";
            MostrarTemporizador(ahora);
            EnviarModo(false);
            for (int id : recordatorios_diferidos_) {
                for (auto& r : cfg_.recordatorios) {
                    if (r.id == id) DecirRecordatorio(r);
                }
            }
            recordatorios_diferidos_.clear();
        } else {
            // Terminó la pausa
            Sonido(sonidos_juli::Campanita);
            Evento("{\"event\":\"POMODORO\",\"fase\":\"fin_pausa\",\"n\":" + Num(pomos_hoy_) + "}");
            Hablar("Terminó la pausa. Pregúntale a Julieta, en una frase, si quiere hacer otro pomodoro.");
            pomo_tipo_.clear();
            fase_ = fase_base_;
            Salida([]() {
                if (PantallaJuli::Instancia()) PantallaJuli::Instancia()->VolverALaCara();
            });
            EnviarModo(false);
        }
        t_sin_tarjeta_ = s;
        return;
    }

    // Si otra tarjeta tapó el temporizador y ya se fue, lo volvemos a poner.
    if (hay_tarjeta) {
        t_sin_tarjeta_ = s;
    } else if (s - t_sin_tarjeta_ >= 3) {
        t_sin_tarjeta_ = s;
        MostrarTemporizador(ahora);
    }
}

// =====================================================================
//  Mensajes y «te extraño»
// =====================================================================
std::string JuliVida::Nombre(const std::string& robot) const {
    if (robot == "papa") return "papá";
    if (robot == "juli") return "Juli";
    return robot;
}

void JuliVida::EntregarMensaje() {
    Mensaje msj = mensajes_.front();
    mensajes_.erase(mensajes_.begin());
    GuardarMensajes();
    ESP_LOGI(TAG, "Entregando mensaje de %s", msj.de.c_str());
    Gesto("mensaje");
    MostrarIcono("mail", "Mensaje de " + Nombre(msj.de), 12);
    Sonido(sonidos_juli::Mensaje);
    Hablar("Llegó un mensaje de " + Nombre(msj.de) + " para Julieta. Dile de quién es y "
           "léeselo tal cual, con cariño: «" + msj.texto + "»");
    SumarAlegria(10);
    Evento("{\"event\":\"MENSAJE\",\"estado\":\"entregado\",\"de\":\"" + Escapar(msj.de) + "\"}");
}

void JuliVida::TeExtrano(const std::string& de) {
    SumarAlegria(10);
    if (fase_ == "dormida") {
        // De noche: solo el corazón LED, sin moverse. Lo cuenta en la mañana.
        Cuerpo("{\"cmd\":\"corazon\",\"m\":\"latido\",\"c\":\"ff0000\",\"bpm\":110,\"b\":40,\"s\":10}");
        te_extrano_noche_ = de;
        return;
    }
    MostrarIcono("favorite", Nombre(de) + " te extraña", 10);
    Gesto("te_extrano");
    Sonido(sonidos_juli::Latido);
    if (pomo_tipo_ != "foco") {
        Hablar("Cuéntale a Julieta, en una frase y con cariño, que " + Nombre(de) +
               " le mandó un «te extraño».");
    }
}

// =====================================================================
//  Avisos del cuerpo y de la pantalla
// =====================================================================
void JuliVida::AlInteractuar(const char* tipo) {
    {
        std::lock_guard<std::recursive_mutex> l(m_);
        int64_t s = Seg();
        t_ultima_interaccion_ = s;
        // +5 de alegría por caricia, mano o charla (máx. una vez por minuto cada una)
        static const char* const kPremios[] = {"TOUCH", "PRESSURE", "HOLD", "charla"};
        for (int i = 0; i < 4; i++) {
            if (strcmp(tipo, kPremios[i]) == 0 && s - t_premio_[i] >= 60) {
                t_premio_[i] = s;
                SumarAlegria(5);
                ActualizarCorazonYCara(false);
            }
        }
        // Primer encuentro del día (toque, proximidad o voz)
        if (saludo_pendiente_ && fase_ != "dormida" && HoraValida(time(nullptr))) {
            // Si ya está conversando, el saludo lo hace la IA (su rol le dice
            // que lea las notas al empezar el día).
            Saludo(strcmp(tipo, "charla") != 0);
        }
    }
    Vaciar();
}

void JuliVida::AlEventoCuerpo(const std::string& evento, const std::string& donde) {
    if (evento == "TOUCH" || evento == "PRESSURE" || evento == "PROXIMITY" || evento == "HOLD") {
        AlInteractuar(evento.c_str());
    }
    if (evento == "HOLD" && donde == "mano") {
        std::string pareja, yo;
        {
            std::lock_guard<std::recursive_mutex> l(m_);
            pareja = cfg_.pareja;
            yo = robot_;
            if (NombreRobot(pareja)) {
                MostrarIcono("favorite", "Le mandé un «te extraño» a " + Nombre(pareja), 4);
            }
        }
        Vaciar();
        if (NombreRobot(pareja)) {
            ESP_LOGI(TAG, "Te extraño -> %s", pareja.c_str());
            JuliNube::GetInstance().PublicarEnRobot(
                pareja, "orden", "{\"cmd\":\"te_extrano\",\"de\":\"" + yo + "\"}");
        }
    }
}

std::string JuliVida::FaseActual() {
    std::lock_guard<std::recursive_mutex> l(m_);
    return fase_.empty() ? "despierta" : fase_;
}

bool JuliVida::EnFoco() {
    std::lock_guard<std::recursive_mutex> l(m_);
    return pomo_tipo_ == "foco";
}

bool JuliVida::SonidosActivos() {
    std::lock_guard<std::recursive_mutex> l(m_);
    return cfg_.sonidos;
}

void JuliVida::YaHablo() {
    std::lock_guard<std::recursive_mutex> l(m_);
    t_ultimo_habla_ = Seg();
}

void JuliVida::AlModoDelCuerpo(const std::string& modo) {
    {
        std::lock_guard<std::recursive_mutex> l(m_);
        if (fase_.empty() || modo == ModoCuerpoDeseado()) return;
        if (Seg() - t_modo_enviado_ < 3) return;      // ya se lo mandamos, esperar
        // El cuerpo se reinició o se perdió la orden: reenviar modo y corazón
        ESP_LOGI(TAG, "El cuerpo está en %s: reenviando modo", modo.c_str());
        EnviarModo(true);
        ActualizarCorazonYCara(true);
    }
    Vaciar();
}

void JuliVida::AlAckCuerpo(const std::string& accion, bool terminado) {
    if (accion != "aburrida" || terminado) return;
    {
        std::lock_guard<std::recursive_mutex> l(m_);
        if (Seg() - t_aburrida_ < 60) return;
        t_aburrida_ = Seg();
        Evento("{\"event\":\"RUTINA\",\"que\":\"aburrida\"}");
    }
    Vaciar();
}

void JuliVida::SumarAlegria(int d) {
    int v = std::clamp(alegria_ + d, 0, 100);
    if (v != alegria_) animo_cambio_ = true;
    alegria_ = v;
}

void JuliVida::SumarEnergia(int d) {
    int v = std::clamp(energia_ + d, 0, 100);
    if (v != energia_) animo_cambio_ = true;
    energia_ = v;
}

// =====================================================================
//  Configuración (§2)
// =====================================================================
void JuliVida::AplicarConfig(const std::string& json, bool guardar) {
    cJSON* root = cJSON_Parse(json.c_str());
    if (root == nullptr || !cJSON_IsObject(root)) {
        ESP_LOGW(TAG, "Config inválida, ignorada");
        cJSON_Delete(root);
        return;
    }
    {
        std::lock_guard<std::recursive_mutex> l(m_);
        Config c;
        c.pareja = Texto(root, "pareja", robot_ == "papa" ? "juli" : "papa");
        c.modo = Texto(root, "modo", "auto");
        c.modo_fecha = Texto(root, "modo_fecha");
        const cJSON* ts = cJSON_GetObjectItem(root, "ts");
        c.ts = cJSON_IsNumber(ts) ? (int64_t)ts->valuedouble : 0;
        const cJSON* clases = cJSON_GetObjectItem(root, "clases");
        int a = ParseMmDd(Texto(clases, "desde").c_str()), b = ParseMmDd(Texto(clases, "hasta").c_str());
        if (a > 0) c.clases_desde = a;
        if (b > 0) c.clases_hasta = b;
        const cJSON* perfiles = cJSON_GetObjectItem(root, "perfiles");
        for (int i = 0; i < 2; i++) {
            const cJSON* p = cJSON_GetObjectItem(perfiles, i == 0 ? "mascota" : "estudio");
            if (p == nullptr) continue;
            Perfil& dst = i == 0 ? c.mascota : c.estudio;
            int x;
            if ((x = ParseHora(Texto(p, "despierta").c_str())) >= 0) dst.despierta = x;
            if ((x = ParseHora(Texto(p, "duerme").c_str())) >= 0) dst.duerme = x;
            dst.aburre = std::clamp(Entero(p, "aburre", dst.aburre), 0, 120);
            int ini = ParseHora(Texto(p, "estudio_ini").c_str());
            int fin = ParseHora(Texto(p, "estudio_fin").c_str());
            if (ini >= 0 && fin > ini) {
                dst.estudio_ini = ini;
                dst.estudio_fin = fin;
            } else if (cJSON_GetObjectItem(p, "estudio_ini") != nullptr) {
                dst.estudio_ini = dst.estudio_fin = -1;
            }
        }
        const cJSON* pomo = cJSON_GetObjectItem(root, "pomodoro");
        c.foco = std::clamp(Entero(pomo, "foco", 25), 1, 90);
        c.pausa = std::clamp(Entero(pomo, "pausa", 5), 1, 30);
        const cJSON* recs = cJSON_GetObjectItem(root, "recordatorios");
        const cJSON* r;
        cJSON_ArrayForEach(r, recs) {
            if ((int)c.recordatorios.size() >= kMaxRecordatorios) break;
            Recordatorio x;
            x.id = Entero(r, "id", 0);
            x.txt = Texto(r, "txt").substr(0, 80 * 2);   // 80 letras (las tildes ocupan 2 bytes)
            if (x.txt.empty()) continue;
            x.hora = ParseHora(Texto(r, "hora").c_str());
            x.cada = std::clamp(Entero(r, "cada", 0), 0, 24 * 60);
            int d = ParseHora(Texto(r, "desde").c_str()), h = ParseHora(Texto(r, "hasta").c_str());
            if (d >= 0) x.desde = d;
            if (h >= 0) x.hasta = h;
            x.dias = ParseDias(cJSON_IsString(cJSON_GetObjectItem(r, "dias"))
                                   ? cJSON_GetObjectItem(r, "dias")->valuestring : nullptr);
            std::string modos = Texto(r, "modos", "me");
            x.en_mascota = modos.find('m') != std::string::npos;
            x.en_estudio = modos.find('e') != std::string::npos;
            const cJSON* on = cJSON_GetObjectItem(r, "on");
            x.on = on == nullptr || cJSON_IsTrue(on);
            if (x.hora < 0 && x.cada <= 0) continue;   // ni hora ni cada: no sirve
            // Si ya sonó este minuto (config repetida), que no vuelva a sonar
            for (auto& viejo : cfg_.recordatorios) {
                if (viejo.id == x.id) x.ultimo_min = viejo.ultimo_min;
            }
            c.recordatorios.push_back(x);
        }
        const cJSON* son = cJSON_GetObjectItem(root, "sonidos");
        c.sonidos = son == nullptr || cJSON_IsTrue(son);
        // Voz de las reacciones: "voz" (defecto), "sonido" o "no"
        ReaccionesJuli::GetInstance().PonerNivel(Texto(root, "reacciones", "voz"));

        cfg_ = c;
        if (guardar && json != config_json_) {
            config_json_ = json;
            Settings s(kNvsVida, true);
            s.SetString("cfg", json);
            ESP_LOGI(TAG, "Config nueva guardada (%d recordatorios, pareja %s)",
                     (int)c.recordatorios.size(), c.pareja.c_str());
        }
        if (!fase_.empty()) {
            t_ultimo_reloj_ = 0;     // recalcular el modo enseguida
            EnviarModo(true);
        }
    }
    cJSON_Delete(root);
    Vaciar();
}

// =====================================================================
//  Órdenes (§3)
// =====================================================================
std::string JuliVida::AplicarOrden(const std::string& json) {
    cJSON* root = cJSON_Parse(json.c_str());
    if (root == nullptr) return "JSON inválido";
    std::string cmd = Texto(root, "cmd");
    if (cmd == "pruebas") {      // misma lista que el tema "pruebas" (§9)
        cJSON_Delete(root);
        return AplicarPruebas(json);
    }
    std::string error;
    bool publicar_memoria = false;
    {
        std::lock_guard<std::recursive_mutex> l(m_);
        if (cmd == "modo") {
            std::string v = Texto(root, "v");
            if (v != "mascota" && v != "estudio" && v != "auto") {
                error = "modo: mascota, estudio o auto";
            } else {
                time_t ahora = time(nullptr);
                cambio_modo_ = v;
                cambio_fecha_ = (v == "auto") ? "" : Hoy();
                cambio_ts_ = std::max<int64_t>((int64_t)ahora, cfg_.ts + 1);
                GuardarCambioModo();
                t_ultimo_reloj_ = 0;   // recalcular enseguida
                ESP_LOGI(TAG, "Modo a mano: %s", v.c_str());
            }
        } else if (cmd == "mensaje") {
            std::string de = Texto(root, "de", cfg_.pareja.c_str());
            std::string texto = Texto(root, "texto");
            if (!NombreRobot(de)) {
                error = "mensaje: 'de' inválido";
            } else if (texto.empty() || texto.size() > kMaxLargoMensaje * 2) {
                error = "mensaje: texto de 1 a 200 caracteres";
            } else if ((int)mensajes_.size() >= kMaxMensajes) {
                error = "ya hay 3 mensajes sin entregar";
            } else {
                mensajes_.push_back({de, texto});
                GuardarMensajes();
            }
        } else if (cmd == "te_extrano") {
            std::string de = Texto(root, "de", cfg_.pareja.c_str());
            if (!NombreRobot(de)) error = "te_extrano: 'de' inválido";
            else TeExtrano(de);
        } else if (cmd == "pomodoro") {
            std::string accion = Texto(root, "accion");
            if (accion == "iniciar") {
                IniciarPomodoro(std::clamp(Entero(root, "foco", 0), 0, 90),
                                std::clamp(Entero(root, "pausa", 0), 0, 30));
            } else if (accion == "parar") {
                PararPomodoro(true);
            } else {
                error = "pomodoro: accion iniciar o parar";
            }
        } else if (cmd == "recordatorio_probar") {
            int id = Entero(root, "id", -1);
            error = "no existe el recordatorio " + Num(id);
            for (auto& r : cfg_.recordatorios) {
                if (r.id == id) {
                    DecirRecordatorio(r);
                    error.clear();
                }
            }
        } else if (cmd == "mem_listar") {
            publicar_memoria = true;
        } else if (cmd == "mem_borrar") {
            int id = Entero(root, "id", -1);
            notas_.erase(std::remove_if(notas_.begin(), notas_.end(),
                                        [id](const Nota& n) { return n.id == id; }),
                         notas_.end());
            GuardarNotas();
            publicar_memoria = true;
        } else if (cmd == "mem_borrar_todo") {
            notas_.clear();
            GuardarNotas();
            publicar_memoria = true;
        } else if (cmd == "animo_reiniciar") {
            alegria_ = energia_ = 70;
            animo_cambio_ = true;
            GuardarAnimo();
            ActualizarCorazonYCara(false);
        } else if (cmd == "voz") {
            error = "voz: llega en la fase 2";
        } else {
            error = "cmd desconocido: " + cmd;
        }
    }
    cJSON_Delete(root);
    Vaciar();
    if (publicar_memoria) PublicarMemoria();
    return error;
}

// =====================================================================
//  Memoria de Juli (notas)
// =====================================================================
std::string JuliVida::FiltroPrivado(const std::string& texto) {
    // Seguidilla de 6 o más dígitos (teléfonos, RUT...), aunque tenga espacios o puntos
    int seguidos = 0;
    for (char c : texto) {
        if (isdigit((unsigned char)c)) {
            if (++seguidos >= 6) return "número largo";
        } else if (c != ' ' && c != '.') {
            seguidos = 0;
        }
    }
    std::string t = Minusculas(texto);
    static const char* const kPalabras[] = {"@",      "http",    "www",  "calle",      "avenida",
                                            "pasaje", "rut",     "clave", "contraseña", "contrasena",
                                            "colegio"};
    for (auto* p : kPalabras) {
        if (strcmp(p, "rut") == 0) {
            // "rut" como palabra suelta (no dentro de "fruta")
            size_t i = t.find("rut");
            while (i != std::string::npos) {
                bool antes = i == 0 || !isalpha((unsigned char)t[i - 1]);
                bool despues = i + 3 >= t.size() || !isalpha((unsigned char)t[i + 3]);
                if (antes && despues) return p;
                i = t.find("rut", i + 1);
            }
        } else if (t.find(p) != std::string::npos) {
            return p;
        }
    }
    return "";
}

std::string JuliVida::Anotar(const std::string& texto, const std::string& preguntar_el) {
    if (texto.empty()) return "Falta el texto.";
    if (texto.size() > kMaxLargoNota * 2) return "Es muy larga: resúmela en menos de 100 letras.";
    if (!FiltroPrivado(texto).empty()) {
        return "Eso mejor no lo anoto: parece un dato privado (dirección, colegio, clave, "
               "teléfono o correo). Anota solo planes, gustos o logros.";
    }
    struct tm f;
    if (!preguntar_el.empty() && !ParseFecha(preguntar_el, f)) {
        return "preguntar_el debe ser una fecha AAAA-MM-DD.";
    }
    if ((int)notas_.size() >= kMaxNotas) {
        // Lleno: se borra la más vieja ya preguntada (o, si no hay, la más vieja)
        auto it = std::find_if(notas_.begin(), notas_.end(),
                               [](const Nota& n) { return n.preguntada || n.p.empty(); });
        notas_.erase(it != notas_.end() ? it : notas_.begin());
    }
    Nota n;
    n.id = siguiente_nota_++;
    n.t = texto;
    n.f = Hoy();
    n.p = preguntar_el;
    notas_.push_back(n);
    GuardarNotas();
    return "";
}

std::string JuliVida::NotasJson(bool marcar_preguntadas) {
    std::string hoy = Hoy();
    std::string j = "[";
    bool cambio = false;
    for (auto& n : notas_) {
        if (j.size() > 1) j += ",";
        j += "{\"id\":" + Num(n.id) + ",\"t\":\"" + Escapar(n.t) + "\",\"f\":\"" + n.f + "\"";
        if (!n.p.empty()) j += ",\"p\":\"" + n.p + "\"";
        j += "}";
        if (marcar_preguntadas && !n.p.empty() && !hoy.empty() && n.p <= hoy && !n.preguntada) {
            n.preguntada = true;
            cambio = true;
        }
    }
    if (cambio) GuardarNotas();
    return j + "]";
}

void JuliVida::GuardarNotas() {
    std::string j = "[";
    for (auto& n : notas_) {
        if (j.size() > 1) j += ",";
        j += "{\"id\":" + Num(n.id) + ",\"t\":\"" + Escapar(n.t) + "\",\"f\":\"" + n.f +
             "\",\"p\":\"" + n.p + "\",\"q\":" + (n.preguntada ? "1" : "0") + "}";
    }
    j += "]";
    Settings s(kNvsMem, true);
    s.SetString("notas", j);
    s.SetInt("sig", siguiente_nota_);
}

void JuliVida::PublicarMemoria() {
    std::string j;
    {
        std::lock_guard<std::recursive_mutex> l(m_);
        j = "{\"notas\":" + NotasJson(false) + ",\"animo\":{\"alegria\":" + Num(alegria_) +
            ",\"energia\":" + Num(energia_) + "},\"pomos_hoy\":" + Num(pomos_hoy_) + "}";
    }
    // QoS 1 y NO retenido: no queda nada guardado en el servidor.
    JuliNube::GetInstance().Publicar("memoria", j, 1, false);
}

// =====================================================================
//  Pruebas del colegio (PROTOCOLO-VIDA §9)
//  Las manda el panel (a mano) o la revisión de SchoolNet de los domingos,
//  como mensaje retenido en el tema "pruebas". Cada envío trae la lista
//  completa: se reemplaza, pero se conserva lo que Juli ya dijo de cada
//  prueba (av, q) si la prueba sigue igual.
// =====================================================================
int JuliVida::DiasHasta(const std::string& hoy, const std::string& fecha) {
    struct tm a, b;
    if (!ParseFecha(hoy, a) || !ParseFecha(fecha, b)) return 9999;
    double d = difftime(mktime(&b), mktime(&a)) / 86400.0;
    return (int)(d < 0 ? d - 0.5 : d + 0.5);
}

std::string JuliVida::Describir(const Prueba& p) {
    std::string tipo = p.tipo.empty() ? "prueba" : Minusculas(p.tipo);
    std::string s = tipo + " de " + p.a;
    if (!p.t.empty() && Minusculas(p.t) != Minusculas(p.a)) s += " («" + p.t + "»)";
    return s;
}

std::string JuliVida::AplicarPruebas(const std::string& json) {
    cJSON* root = cJSON_Parse(json.c_str());
    if (root == nullptr) return "pruebas: JSON inválido";
    const cJSON* lista = cJSON_GetObjectItem(root, "lista");
    if (!cJSON_IsArray(lista)) {
        cJSON_Delete(root);
        return "pruebas: falta la lista";
    }
    const cJSON* ts_j = cJSON_GetObjectItem(root, "ts");
    int64_t ts = cJSON_IsNumber(ts_j) ? (int64_t)ts_j->valuedouble : 0;
    std::string desde = Cortar(Texto(root, "desde", "panel"), 16);
    std::vector<Prueba> nuevas;
    const cJSON* x;
    cJSON_ArrayForEach(x, lista) {
        Prueba p;
        p.f = Texto(x, "f");
        struct tm f;
        if (!ParseFecha(p.f, f)) continue;
        p.f = Fecha(f);
        p.h = Cortar(Texto(x, "h"), 5);
        p.a = Cortar(Texto(x, "a"), 40);
        p.tipo = Cortar(Texto(x, "tipo"), 20);
        p.t = Cortar(Texto(x, "t"), 60);
        if (p.a.empty() && p.t.empty()) continue;
        if (p.a.empty()) p.a = p.t;
        nuevas.push_back(p);
    }
    cJSON_Delete(root);
    std::sort(nuevas.begin(), nuevas.end(),
              [](const Prueba& a, const Prueba& b) { return a.f + a.h < b.f + b.h; });
    {
        std::lock_guard<std::recursive_mutex> l(m_);
        if (ts != 0 && ts == pruebas_ts_) return "";   // el mismo envío (llega de nuevo al reconectar)
        for (auto& n : nuevas) {
            for (auto& v : pruebas_) {
                if (v.f == n.f && v.a == n.a && v.t == n.t) {
                    n.av = v.av;
                    n.q = v.q;
                }
            }
        }
        pruebas_.swap(nuevas);
        pruebas_ts_ = ts;
        pruebas_desde_ = desde;
        LimpiarPruebas();     // quita las muy viejas y deja máx. 16
        GuardarPruebas();
        ESP_LOGI(TAG, "Pruebas: %d (desde %s)", (int)pruebas_.size(), desde.c_str());
        Evento("{\"event\":\"PRUEBAS\",\"n\":" + Num(pruebas_.size()) + "}");
    }
    Vaciar();
    return "";
}

// Quita las pruebas de hace más de 7 días y, si sobran, las más lejanas.
void JuliVida::LimpiarPruebas() {
    std::string hoy = Hoy();
    if (hoy.empty()) return;
    size_t antes = pruebas_.size();
    pruebas_.erase(std::remove_if(pruebas_.begin(), pruebas_.end(),
                                  [&](const Prueba& p) { return DiasHasta(hoy, p.f) < -7; }),
                   pruebas_.end());
    if ((int)pruebas_.size() > kMaxPruebas) pruebas_.resize(kMaxPruebas);
    if (pruebas_.size() != antes) GuardarPruebas();
}

// "prueba de Ciencias el jueves 18; entrega de Tecnología mañana"
std::string JuliVida::PruebasProximas(int desde_dia, int hasta_dia, bool marcar) {
    std::string hoy = Hoy();
    if (hoy.empty()) return "";
    std::string r;
    bool cambio = false;
    for (auto& p : pruebas_) {
        int d = DiasHasta(hoy, p.f);
        if (d < desde_dia || d > hasta_dia) continue;
        if (marcar && p.av == hoy) continue;      // ya lo dijo hoy
        struct tm f;
        ParseFecha(p.f, f);
        std::string cuando = d == 1 ? "mañana" : "el " + std::string(kDias[f.tm_wday]) + " " +
                                                     Num(f.tm_mday);
        if (!r.empty()) r += "; ";
        r += Describir(p) + " " + cuando;
        if (marcar) {
            p.av = hoy;
            cambio = true;
        }
    }
    if (cambio) GuardarPruebas();
    return r;
}

// A las 19:00, si mañana hay prueba y Juli no lo dijo hoy (no hubo horario
// de estudio, o estaba apagada), lo recuerda una vez.
void JuliVida::RevisarPruebasTarde(const struct tm& t) {
    int m = t.tm_hour * 60 + t.tm_min;
    if (m < kHoraAvisoTarde || fase_base_ != "despierta" || pomo_tipo_ == "foco") return;
    std::string prox = PruebasProximas(1, 1, true);
    if (prox.empty()) return;
    Hablar("Recuérdale a Julieta, con cariño y en una frase, que mañana tiene: " + prox +
           ". Pregúntale si quiere repasar un ratito o si ya se siente lista.");
    Gesto("saludo");
    Sonido(sonidos_juli::Campanita);
    MostrarTexto("Mañana", Cortar(prox, 90), 12);
}

std::string JuliVida::PruebasJson(bool para_ia) {
    std::string hoy = Hoy();
    std::string j = "[";
    for (auto& p : pruebas_) {
        if (j.size() > 1) j += ",";
        j += "{\"f\":\"" + p.f + "\",\"h\":\"" + Escapar(p.h) + "\",\"a\":\"" + Escapar(p.a) +
             "\",\"tipo\":\"" + Escapar(p.tipo) + "\",\"t\":\"" + Escapar(p.t) + "\"";
        if (para_ia) {
            struct tm f;
            ParseFecha(p.f, f);
            j += ",\"dia\":\"" + std::string(kDias[f.tm_wday]) + "\"";
            if (!hoy.empty()) j += ",\"faltan_dias\":" + Num(DiasHasta(hoy, p.f));
        } else {
            j += ",\"av\":\"" + p.av + "\",\"q\":" + (p.q ? "1" : "0");
        }
        j += "}";
    }
    return j + "]";
}

void JuliVida::GuardarPruebas() {
    Settings s(kNvsMem, true);
    s.SetString("pruebas", PruebasJson(false));
    s.SetInt("pr_ts", (int32_t)pruebas_ts_);
    s.SetString("pr_de", pruebas_desde_);
}

// =====================================================================
//  NVS
// =====================================================================
void JuliVida::CargarNvs() {
    std::lock_guard<std::recursive_mutex> l(m_);
    cfg_.pareja = robot_ == "papa" ? "juli" : "papa";
    std::string cfg;
    {
        Settings s(kNvsVida, false);
        cfg = s.GetString("cfg");
        alegria_ = std::clamp((int)s.GetInt("ale", 70), 0, 100);
        energia_ = std::clamp((int)s.GetInt("ene", 70), 0, 100);
        cambio_modo_ = s.GetString("cm");
        cambio_fecha_ = s.GetString("cf");
        cambio_ts_ = s.GetInt("ct", 0);
        std::string msj = s.GetString("msj");
        cJSON* arr = cJSON_Parse(msj.c_str());
        const cJSON* x;
        cJSON_ArrayForEach(x, arr) {
            if ((int)mensajes_.size() < kMaxMensajes) mensajes_.push_back({Texto(x, "de"), Texto(x, "texto")});
        }
        cJSON_Delete(arr);
    }
    {
        Settings s(kNvsMem, false);
        siguiente_nota_ = s.GetInt("sig", 1);
        cJSON* arr = cJSON_Parse(s.GetString("notas").c_str());
        const cJSON* x;
        cJSON_ArrayForEach(x, arr) {
            Nota n;
            n.id = Entero(x, "id", 0);
            n.t = Texto(x, "t");
            n.f = Texto(x, "f");
            n.p = Texto(x, "p");
            n.preguntada = Entero(x, "q", 0) != 0;
            if (!n.t.empty()) notas_.push_back(n);
            siguiente_nota_ = std::max(siguiente_nota_, n.id + 1);
        }
        cJSON_Delete(arr);
        // Pruebas del colegio
        pruebas_ts_ = s.GetInt("pr_ts", 0);
        pruebas_desde_ = s.GetString("pr_de");
        arr = cJSON_Parse(s.GetString("pruebas").c_str());
        cJSON_ArrayForEach(x, arr) {
            Prueba p;
            p.f = Texto(x, "f");
            p.h = Texto(x, "h");
            p.a = Texto(x, "a");
            p.tipo = Texto(x, "tipo");
            p.t = Texto(x, "t");
            p.av = Texto(x, "av");
            p.q = Entero(x, "q", 0) != 0;
            if (!p.f.empty() && (int)pruebas_.size() < kMaxPruebas) pruebas_.push_back(p);
        }
        cJSON_Delete(arr);
    }
    if (!cfg.empty()) {
        config_json_ = cfg;
        AplicarConfig(cfg, false);      // funciona aunque no haya internet
    }
}

void JuliVida::GuardarAnimo() {
    Settings s(kNvsVida, true);
    s.SetInt("ale", alegria_);
    s.SetInt("ene", energia_);
}

void JuliVida::GuardarMensajes() {
    std::string j = "[";
    for (auto& m : mensajes_) {
        if (j.size() > 1) j += ",";
        j += "{\"de\":\"" + Escapar(m.de) + "\",\"texto\":\"" + Escapar(m.texto) + "\"}";
    }
    Settings s(kNvsVida, true);
    s.SetString("msj", j + "]");
}

void JuliVida::GuardarCambioModo() {
    Settings s(kNvsVida, true);
    s.SetString("cm", cambio_modo_);
    s.SetString("cf", cambio_fecha_);
    s.SetInt("ct", (int32_t)cambio_ts_);
}

std::string JuliVida::Hoy() const {
    time_t ahora = time(nullptr);
    if (!HoraValida(ahora)) return "";
    struct tm t;
    localtime_r(&ahora, &t);
    return Fecha(t);
}

// =====================================================================
//  Estado para el panel (§5)
// =====================================================================
std::string JuliVida::FragmentoEstado() {
    std::lock_guard<std::recursive_mutex> l(m_);
    std::string j = ",\"modo\":\"" + modo_hoy_ + "\",\"fase\":\"" +
                    (fase_.empty() ? "despierta" : fase_) + "\",\"alegria\":" + Num(alegria_) +
                    ",\"energia\":" + Num(energia_) + ",\"pomos_hoy\":" + Num(pomos_hoy_) +
                    ",\"msj_pend\":" + Num(mensajes_.size()) + ",\"pruebas\":" +
                    Num(pruebas_.size()) + ",\"pruebas_ts\":" + Num(pruebas_ts_);
    if (!pomo_tipo_.empty()) {
        j += ",\"pomo\":{\"tipo\":\"" + pomo_tipo_ + "\",\"fin\":" + Num((int64_t)pomo_fin_) + "}";
    }
    return j;
}

// =====================================================================
//  Herramientas MCP para la IA (self.juli.*)
// =====================================================================
void JuliVida::RegistrarHerramientasMcp() {
    auto& mcp = McpServer::GetInstance();

    mcp.AddTool(
        "self.juli.estado",
        "Tu estado de vida: modo (mascota = vacaciones, estudio = año escolar), fase "
        "(despierta, estudio = horario de tareas, pomodoro, pausa, dormida), hora y día, "
        "ánimo (alegria y energia 0-100) y pomodoros de hoy. Úsalo al empezar cada "
        "conversación para portarte según el modo.",
        PropertyList(),
        [this](const PropertyList&) -> ToolResult {
            std::lock_guard<std::recursive_mutex> l(m_);
            time_t ahora = time(nullptr);
            std::string j = "{\"modo\":\"" + modo_hoy_ + "\",\"fase\":\"" +
                            (fase_.empty() ? "despierta" : fase_) + "\"";
            if (HoraValida(ahora)) {
                struct tm t;
                localtime_r(&ahora, &t);
                char h[8];
                strftime(h, sizeof(h), "%H:%M", &t);
                j += ",\"hora\":\"" + std::string(h) + "\",\"dia\":\"" + kDias[t.tm_wday] +
                     "\",\"fecha\":\"" + Fecha(t) + "\"";
            } else {
                j += ",\"hora\":\"desconocida\"";
            }
            j += ",\"alegria\":" + Num(alegria_) + ",\"energia\":" + Num(energia_) +
                 ",\"pomodoros_hoy\":" + Num(pomos_hoy_);
            if (!pomo_tipo_.empty()) {
                j += ",\"pomodoro\":{\"tipo\":\"" + pomo_tipo_ + "\",\"minutos_restantes\":" +
                     Num(std::max<int64_t>(0, (pomo_fin_ - ahora + 59) / 60)) + "}";
            }
            return j + "}";
        });

    mcp.AddTool(
        "self.juli.memoria.anotar",
        "Anota en tu memoria algo que Julieta te contó: un plan, un gusto o un logro "
        "(máx. 100 letras). Si es algo que va a pasar (una prueba, un paseo), pon en "
        "preguntar_el la fecha AAAA-MM-DD en que le preguntarás cómo le fue. NUNCA anotes "
        "direcciones, colegio, contraseñas, teléfonos, correos, salud ni cosas tristes o privadas.",
        PropertyList({Property("texto", kPropertyTypeString),
                      Property("preguntar_el", kPropertyTypeString, std::string(""))}),
        [this](const PropertyList& props) -> ToolResult {
            std::string err;
            {
                std::lock_guard<std::recursive_mutex> l(m_);
                err = Anotar(props["texto"].value<std::string>(),
                             props["preguntar_el"].value<std::string>());
            }
            if (!err.empty()) return std::unexpected(err);
            return std::string("Anotado.");
        });

    mcp.AddTool(
        "self.juli.memoria.leer",
        "Lee tus notas sobre Julieta (planes, gustos, logros). Las que tienen p igual o "
        "anterior a hoy son para preguntarle cómo le fue.",
        PropertyList(),
        [this](const PropertyList&) -> ToolResult {
            std::lock_guard<std::recursive_mutex> l(m_);
            return "{\"hoy\":\"" + Hoy() + "\",\"notas\":" + NotasJson(true) + "}";
        });

    mcp.AddTool(
        "self.juli.pruebas",
        "Pruebas y entregas del colegio de Julieta que vienen (y las de la última semana): "
        "fecha, día, hora, asignatura (a), tipo y título (t), y faltan_dias (0 = hoy, 1 = "
        "mañana, negativo = ya pasó). Úsalo cuando hable de estudiar, del colegio o de la "
        "semana, para proponerle repasar con tiempo. No las anotes en tu memoria: ya están aquí.",
        PropertyList(),
        [this](const PropertyList&) -> ToolResult {
            std::lock_guard<std::recursive_mutex> l(m_);
            return "{\"hoy\":\"" + Hoy() + "\",\"pruebas\":" + PruebasJson(true) + "}";
        });

    mcp.AddTool(
        "self.juli.pomodoro",
        "Pomodoro para estudiar: accion iniciar (foco y pausa en minutos, opcionales; si "
        "van en 0 se usa la configuración, normalmente 25 y 5) o parar. Muestra un "
        "temporizador en la pantalla y avisa al terminar.",
        PropertyList({Property("accion", kPropertyTypeString),
                      Property("foco", kPropertyTypeInteger, 0, 0, 90),
                      Property("pausa", kPropertyTypeInteger, 0, 0, 30)}),
        [this](const PropertyList& props) -> ToolResult {
            std::string accion = props["accion"].value<std::string>();
            {
                std::lock_guard<std::recursive_mutex> l(m_);
                if (accion == "iniciar") {
                    IniciarPomodoro(props["foco"].value<int>(), props["pausa"].value<int>());
                } else if (accion == "parar") {
                    PararPomodoro(true);
                } else {
                    return std::unexpected(std::string("accion debe ser iniciar o parar"));
                }
            }
            Vaciar();
            return true;
        });
}
