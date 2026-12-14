# Firmware de Juli

- `cabeza/` – placa propia de Xiaozhi «juli/juli-head-1.75» (Waveshare ESP32-S3 AMOLED 1.75 / 1.75C). Se copia a `main/boards/juli/juli-head-1.75/` de Xiaozhi (commit `458be77`, ESP-IDF 6.1.1). Instrucciones en `cabeza/GUIA.md`.
  - v5 (14-dic-2026): voz y sonidos de las emociones (`reacciones_juli.cc`, `sonidos_reacciones.h`, generados con `sonidos-reacciones/generar.py`).
- `cuerpo-v3/` – cuerpo (XIAO ESP32S3, PlatformIO). v3 + caída (FALL / RIGHTED) con el MPU6050.

Sin claves ni datos del servidor: se escriben en cada robot desde su portal Wi-Fi.
La vista previa de la cara y las reacciones está en `/ojos/`.
