# Robot Juli – cabeza (juli-head-1.75)

Placa propia basada en `waveshare/esp32-s3-touch-amoled-1.75` (mismos pines de
pantalla, audio, táctil y PMIC), con un enlace UART al cuerpo del robot
(XIAO ESP32S3).

- UART1: TX = GPIO17 → XIAO D7, RX = GPIO18 ← XIAO D6, 115200 8N1, GND común.
- Protocolo: `PROTOCOLO.md` del firmware del cuerpo (una línea JSON por mensaje).
- `enlace_cuerpo.cc`: lectura de la UART, latido cada 500 ms, watchdog de 2 s,
  reenvío de emociones al cuerpo y herramientas MCP `self.robot.*`.

Compilar:

```sh
python scripts/build.py juli/juli-head-1.75 --name juli-head-1.75  --language es-ES
python scripts/build.py juli/juli-head-1.75 --name juli-head-1.75c --language es-ES
```
