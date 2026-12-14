// =====================================================================
//  juli_vida.h  –  La "vida" de Juli: modos Mascota y Estudio
//
//  Contrato: vida-juli/PROTOCOLO-VIDA.md (diseño en el doc maestro A14).
//
//  Piénsalo como el programa principal de un PLC con un reloj:
//    - cada 1 s revisa el pomodoro, los mensajes pendientes y la cola de
//      cosas que Juli tiene que decir;
//    - cada 30 s mira la hora y decide el modo del día (mascota/estudio),
//      la fase (despierta, estudio, pomodoro, pausa, dormida), los
//      recordatorios y el ánimo.
//
//  Qué guarda en la memoria del ESP32 (NVS):
//    "juli_vida": la config que manda el panel, el ánimo, los mensajes
//                 pendientes y el cambio de modo a mano.
//    "juli_mem":  las notas de la memoria de Juli (máx. 30) y las pruebas
//                 del colegio (máx. 16, tema "pruebas", PROTOCOLO-VIDA §9).
//
//  Hora: la que pone Xiaozhi al conectarse + zona horaria de Chile.
//  Sin hora válida: modo Mascota, sin rutinas ni recordatorios.
// =====================================================================
#pragma once

#include <cstdint>
#include <ctime>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

class JuliVida {
public:
    static JuliVida& GetInstance() {
        static JuliVida instancia;
        return instancia;
    }

    // Pone la zona horaria, lee la NVS y arranca la tarea. Llamar una vez.
    void Iniciar();

    // Herramientas MCP para la IA: self.juli.*
    void RegistrarHerramientasMcp();

    // Config completa del panel (tema "config", retenido). guardar=true la
    // escribe en la NVS para usarla aunque no haya internet.
    void AplicarConfig(const std::string& json, bool guardar);

    // Pruebas del colegio (tema "pruebas", retenido, u orden "pruebas").
    // Reemplaza la lista entera. Devuelve "" o el motivo del error.
    std::string AplicarPruebas(const std::string& json);

    // Órdenes nuevas de §3 (modo, mensaje, te_extrano, pomodoro...).
    // Devuelve "" si salió bien, o el motivo del error. Si la orden no es
    // de la vida, devuelve "cmd desconocido: ...".
    std::string AplicarOrden(const std::string& json);

    // Avisos del cuerpo y de la pantalla
    void AlInteractuar(const char* tipo);   // TOUCH, PRESSURE, HOLD, PROXIMITY, charla
    void AlEventoCuerpo(const std::string& evento, const std::string& donde);
    void AlModoDelCuerpo(const std::string& modo);   // viene en su latido
    void AlAckCuerpo(const std::string& accion, bool terminado);

    // Campos extra para el tema "estado" (empieza con coma).
    std::string FragmentoEstado();

    // Para las reacciones (reacciones_juli.cc)
    std::string FaseActual();          // "despierta", "estudio", "pomodoro", "pausa", "dormida"
    bool EnFoco();                     // pomodoro de foco corriendo: no conversar
    bool SonidosActivos();             // config "sonidos"
    void YaHablo();                    // una reacción hizo hablar a Juli: la cola espera

private:
    JuliVida() = default;

    // ---------- Configuración (§2) ----------
    struct Perfil {
        int despierta = 9 * 60 + 30;   // minutos desde las 00:00
        int duerme = 22 * 60 + 30;
        int aburre = 3;                // minutos
        int estudio_ini = -1;          // -1 = sin horario de estudio
        int estudio_fin = -1;
    };
    struct Recordatorio {
        int id = 0;
        std::string txt;
        int hora = -1;                 // una vez al día (minutos) o...
        int cada = 0;                  // ...cada N minutos entre desde y hasta
        int desde = 0, hasta = 24 * 60 - 1;
        uint8_t dias = 0x7f;           // bit 0 = lunes ... bit 6 = domingo
        bool en_mascota = true, en_estudio = true;
        bool on = true;
        int64_t ultimo_min = -1;       // último minuto (absoluto) en que sonó
    };
    struct Config {
        std::string pareja;
        std::string modo = "auto";
        std::string modo_fecha;
        int64_t ts = 0;
        int clases_desde = 301, clases_hasta = 1212;   // MMDD
        Perfil mascota;
        Perfil estudio{7 * 60, 21 * 60 + 30, 10, 16 * 60, 18 * 60};
        int foco = 25, pausa = 5;
        std::vector<Recordatorio> recordatorios;
        bool sonidos = true;
    };

    struct Nota {
        int id = 0;
        std::string t, f, p;           // texto, fecha anotada, fecha para preguntar
        bool preguntada = false;
    };
    struct Prueba {
        std::string f, h, a, tipo, t;  // fecha AAAA-MM-DD, hora, asignatura, tipo, título
        std::string av;                // último día en que Juli avisó (AAAA-MM-DD)
        bool q = false;                // ya le preguntó cómo le fue
    };
    struct Mensaje {
        std::string de, texto;
    };

    // ---------- Tarea ----------
    void Tarea();
    void Tick();                       // cada 1 s (con el candado puesto)
    void Reloj(time_t ahora);          // cada 30 s (con el candado puesto)
    void Vaciar();                     // ejecuta las salidas sin el candado

    // ---------- Cálculos de calendario ----------
    static bool HoraValida(time_t t);
    std::string ModoCalendario(const struct tm& t) const;
    std::string ModoPara(const struct tm& t) const;   // con el cambio a mano
    const Perfil& PerfilDe(const std::string& modo) const;
    void ModoEfectivo(std::string& modo, std::string& fecha, int64_t& ts) const;
    std::string FaseBase(const struct tm& t);
    std::string ModoCuerpoDeseado() const;

    // ---------- Acciones (se encolan en salidas_) ----------
    void Salida(std::function<void()> fn) { salidas_.push_back(std::move(fn)); }
    void Cuerpo(const std::string& linea);
    void Gesto(const char* gesto);
    void Sonido(std::string_view ogg);
    void Hablar(const std::string& instruccion);
    void Frase(const std::string& texto);           // solo en pantalla
    void Evento(const std::string& json);
    void MostrarIcono(const char* icono, const std::string& texto, int segundos);
    void MostrarTexto(const std::string& titulo, const std::string& texto, int segundos);
    void EnviarModo(bool forzar);
    void ActualizarCorazonYCara(bool forzar);

    // ---------- Rutinas ----------
    void Despertar();
    void Dormir();
    void Saludo(bool hablar);
    void DecirRecordatorio(const Recordatorio& r);
    void RevisarRecordatorios(time_t ahora, const struct tm& t);
    void IniciarPomodoro(int foco, int pausa);
    void PararPomodoro(bool avisar);
    void TickPomodoro(time_t ahora, bool hay_tarjeta);
    void MostrarTemporizador(time_t ahora);
    void EntregarMensaje();
    void TeExtrano(const std::string& de);
    void SumarAlegria(int d);
    void SumarEnergia(int d);

    // ---------- Memoria (notas) ----------
    static std::string FiltroPrivado(const std::string& texto);
    std::string Anotar(const std::string& texto, const std::string& preguntar_el);
    std::string NotasJson(bool marcar_preguntadas);
    void GuardarNotas();
    void PublicarMemoria();

    // ---------- Pruebas del colegio ----------
    static int DiasHasta(const std::string& hoy, const std::string& fecha);   // 1 = mañana
    static std::string Describir(const Prueba& p);
    std::string PruebasJson(bool para_ia);
    void GuardarPruebas();
    void LimpiarPruebas();
    std::string PruebasProximas(int desde_dia, int hasta_dia, bool marcar);
    void RevisarPruebasTarde(const struct tm& t);

    // ---------- NVS ----------
    void CargarNvs();
    void GuardarAnimo();
    void GuardarMensajes();
    void GuardarCambioModo();

    std::string Hoy() const;           // "AAAA-MM-DD" ("" sin hora válida)
    std::string Nombre(const std::string& robot) const;   // "papa" -> "papá"

    std::recursive_mutex m_;
    std::vector<std::function<void()>> salidas_;
    bool iniciado_ = false;

    std::string robot_ = "juli";
    std::string config_json_;
    Config cfg_;
    // Cambio de modo a mano por orden (gana si es más nuevo que la config)
    std::string cambio_modo_, cambio_fecha_;
    int64_t cambio_ts_ = 0;

    // Estado del día
    std::string modo_hoy_ = "mascota";
    std::string fase_;                 // "" = todavía no calculada
    std::string fase_base_;
    int dia_ = 0;                      // AAAAMMDD
    bool saludo_pendiente_ = false;
    int64_t ultimo_bostezo_min_ = -1;
    int64_t ultimo_min_revisado_ = -1;
    std::string te_extrano_noche_;     // quién la extrañó mientras dormía
    int64_t t_ultimo_reloj_ = 0;

    // Ánimo
    int alegria_ = 70, energia_ = 70;
    bool animo_cambio_ = false;
    int64_t t_guardar_animo_ = 0;
    int64_t t_ultima_interaccion_ = 0;
    int64_t t_ultimo_bajon_ = 0;
    int64_t t_ultimo_cansancio_ = 0;
    int64_t t_premio_[4] = {0, 0, 0, 0};
    int64_t t_aburrida_ = 0;

    // Pomodoro
    std::string pomo_tipo_;            // "", "foco" o "pausa"
    time_t pomo_ini_ = 0, pomo_fin_ = 0;
    int pomo_foco_ = 25, pomo_pausa_ = 5;
    bool pomo_mitad_ = false;
    int pomos_hoy_ = 0;
    int64_t t_sin_tarjeta_ = 0;
    std::vector<int> recordatorios_diferidos_;

    // Mensajes de la pareja y cosas por decir
    std::vector<Mensaje> mensajes_;
    std::vector<std::string> cola_habla_;
    int64_t t_ultimo_habla_ = 0;
    int64_t t_ultima_entrega_ = 0;

    // Cuerpo
    std::string modo_cuerpo_enviado_;
    int64_t t_modo_enviado_ = 0;
    std::string corazon_enviado_;
    std::string cara_reposo_;

    // Memoria
    std::vector<Nota> notas_;
    int siguiente_nota_ = 1;

    // Pruebas del colegio
    std::vector<Prueba> pruebas_;
    int64_t pruebas_ts_ = 0;           // "ts" del último envío (segundos Unix)
    std::string pruebas_desde_;        // "schoolnet" o "panel"
};
