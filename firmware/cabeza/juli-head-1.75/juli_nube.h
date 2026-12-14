// =====================================================================
//  juli_nube.h  –  La cabeza habla con las apps (panel de robots, ajedrez)
//
//  Dos caminos:
//   1) MQTT por TLS al servidor privado EMQX Serverless (sirve aunque los
//      robots estén en casas distintas). Temas, ver panel-robots/LEEME.md:
//        julirobot/v1/<robot>/online  robot publica, retenido + última voluntad
//        julirobot/v1/<robot>/estado  robot publica cada 2 s y al cambiar
//        julirobot/v1/<robot>/evento  robot publica los eventos del cuerpo
//        julirobot/v1/<robot>/orden   el robot ESCUCHA (gestos, emociones)
//   2) HTTP en la red de la casa: POST http://<IP>/juli (app de ajedrez,
//      ver app-ajedrez/LEEME.md).
//
//  Servidor, usuario, contraseña y nombre del robot NO están en el código:
//  se guardan en la memoria del ESP32 (NVS, espacio "juli") desde la
//  página de configuración Wi-Fi (http://192.168.4.1 → sección "Robot Juli").
//
//  No choca con Xiaozhi: Xiaozhi usa su propio cliente MQTT, con su propio
//  servidor y sus datos en el espacio NVS "mqtt". Este es otro cliente aparte.
// =====================================================================
#pragma once

#include <string>
#include <vector>

#include <esp_event.h>
#include <esp_http_server.h>
#include <esp_timer.h>
#include <mqtt_client.h>
#include <wifi_config_group.h>

class JuliNube {
public:
    static JuliNube& GetInstance() {
        static JuliNube instancia;
        return instancia;
    }

    // Sección "Robot Juli" para la página de configuración Wi-Fi.
    static wifi_config::Group GrupoPortal();

    // Llamar después de arrancar el Wi-Fi. Cuando haya IP, arranca MQTT y HTTP.
    void Iniciar();

    // Id del robot guardado en la NVS ("juli" si no hay), sin arrancar nada.
    static std::string RobotGuardado();

    // Publicar en julirobot/v1/<este robot>/<sufijo>. Devuelve false si no hay MQTT.
    bool Publicar(const char* sufijo, const std::string& json, int qos, bool retenido);
    // Publicar en el tema de OTRO robot (la pareja): julirobot/v1/<robot>/<sufijo>
    bool PublicarEnRobot(const std::string& robot, const char* sufijo, const std::string& json);
    void PublicarEvento(const std::string& json);

private:
    JuliNube() = default;

    struct Config {
        std::string host;      // p. ej. xxxxxxxx.ala.us-east-1.emqxsl.com ("" = sin MQTT)
        int port = 8883;       // MQTT con TLS
        std::string usuario;
        std::string clave;
        std::string robot;     // "juli" o "papa"
        std::string nombre;    // "Juli"
    };
    static Config LeerConfig();

    static void AlTenerIp(void* arg, esp_event_base_t base, int32_t id, void* data);
    static void EventoMqtt(void* arg, esp_event_base_t base, int32_t id, void* data);
    static esp_err_t PostJuli(httpd_req_t* req);
    static esp_err_t OptionsJuli(httpd_req_t* req);

    void ArrancarMqtt();
    void ArrancarHttp();
    void PublicarEstado();
    std::string Tema(const char* sufijo) const;

    Config cfg_;
    bool iniciado_ = false;
    bool en_marcha_ = false;
    esp_mqtt_client_handle_t mqtt_ = nullptr;
    bool mqtt_conectado_ = false;
    httpd_handle_t http_ = nullptr;
    esp_timer_handle_t temporizador_estado_ = nullptr;
    uint32_t contador_ = 0;
    int64_t t_ultimo_estado_us_ = 0;
    std::string ultimo_estado_json_;
};
