# Panel de Juli

Página web (un solo `index.html`, sin librerías) para **crear animaciones** de los robots y **ver cómo están**. Hecha el 13-dic-2026 sobre el firmware del cuerpo v2 (`firmware-cuerpo/platformio/src/gestos.cpp`, `PROTOCOLO.md`).

## Crear animación
- Línea de tiempo por pasos, igual que `struct Paso` del firmware: `{yaw, pitch, brazoIzq, brazoDer, ms, vib}`.
- Límites del firmware: yaw −60…60, pitch −25…25, brazos 0…120. «mantener» = la `M` del firmware.
- La vista previa usa el mismo cálculo que `actualizarMovimiento()`: rampa en S desde la posición actual, y al final vuelve a reposo en 700 ms.
- Los 21 gestos del firmware se abren como copia. «Guardar» los deja en «Mías» (se guardan en el navegador de ese dispositivo).
- Exporta **C++** (se pega en `gestos.cpp` + una línea en `GESTOS[]`) y **JSON** (para guardar o pasar a otro dispositivo; se importa en la pestaña «Importar»).
- «Cara en este paso» solo existe en la vista previa y el JSON: el firmware actual tiene una sola emoción por gesto.

## Mis robots
- Modo **Demo** (por defecto): simula los dos robots con los eventos de la tabla de `PROTOCOLO.md` (TOUCH, PRESSURE, PROXIMITY, LIFTED, PLACED, SHAKE, aburrida) y responde a «Hacer gesto» / «Probar en el robot».
- Modo **Conectado**: MQTT por WebSocket seguro, el **mismo deployment de EMQX Serverless que el ajedrez** (ver `app-ajedrez/LEEME.md`: `wss://<host>.emqxsl.com:8084/mqtt`, usuario y contraseña de Access Control → Authentication). Funciona aunque los robots estén en casas distintas. Usa `vendor/mqtt.min.js` (MQTT.js 5.15.2, MIT), copiado del ajedrez. Si el panel está en el mismo sitio que el ajedrez, toma solo sus datos del servidor.

### Temas MQTT (prefijo propio: `julirobot/v1/<robot>/…`, con `<robot>` = `juli` o `papa`, los mismos ids del ajedrez)
| Tema | Quién publica | QoS / retenido | Contenido |
|---|---|---|---|
| `julirobot/v1/<robot>/online` | robot | 1, retenido, también como LWT | `{"on":true,"nombre":"Juli"}` / LWT `{"on":false}` |
| `julirobot/v1/<robot>/estado` | robot, cada 2 s y al cambiar | 0, retenido | `{"hb":1234,"state":"EN_GESTO","gesture":"feliz","emotion":"happy","cuerpo":true,"servos":[0,10,90,90]}` |
| `julirobot/v1/<robot>/evento` | robot | 1, no retenido | `{"event":"TOUCH","where":"cabeza"}` (tal cual llega del cuerpo) |
| `julirobot/v1/<robot>/orden` | panel (y en el futuro el ajedrez) | 1, no retenido | `{"cmd":"gesture","action":"saludo"}`, `{"cmd":"emotion","name":"happy"}` o `{"cmd":"anim",...}` |

- El panel se suscribe a `julirobot/v1/+/+`. Marca un robot «Sin conexión» con `online:false` o si pasan 10 s sin `estado`.
- `servos` es opcional (requiere que el cuerpo mande sus ángulos en el latido, v2). `cuerpo:false` = la cabeza no oye al cuerpo hace 2 s.
- La cabeza reenvía `gesture`/`emotion` tal cual al cuerpo por UART (ya lo entiende).
- `anim` (v2, el cuerpo todavía no lo soporta): `{"cmd":"anim","name":"x","emotion":"happy","pasos":[[yaw,pitch,izq,der,ms,vib],...]}` (`null` = mantener). Por la UART (máx. 120 caracteres por línea) la cabeza lo parte en `{"anim":"x","emotion":"happy","n":N}`, N líneas `{"p":[...]}` y `{"go":1}`.
- Pendiente en la cabeza: cliente MQTT (esp-mqtt de ESP-IDF, `wss://` 8084 con usuario/contraseña) que publique esos temas. Conviene un usuario EMQX aparte para cada robot.
- Probado el 13-dic con un servidor MQTT local y un robot simulado: estado, en línea/sin conexión, «Hacer gesto» y «Probar en el robot» llegan al tema `orden`.

## Usarla con los robots de verdad
Dentro de Claude el navegador bloquea las conexiones a otros servidores, así que el modo Conectado solo funciona con el panel hospedado aparte: lo más fácil es subir esta carpeta (con `vendor/`) al mismo GitHub Pages del ajedrez, por ejemplo como `/panel-robots/`. Para probar en casa: `python3 -m http.server 8000` en esta carpeta y abrir `http://IP-DEL-MAC:8000`.

## Vida de Juli (13-dic-2026, doc maestro A14)
Pestaña nueva «Vida de Juli» (`#vida`), una configuración por robot, guardada en el navegador y enviada como mensaje **retenido** a `julirobot/v1/<robot>/config`.
- Modo: según calendario (fechas de clases, lunes a viernes = Estudio) o a mano (Mascota / Estudio, dura hasta el siguiente cambio del calendario). Barra del día con sueño, horario de estudio y recordatorios.
- Horarios por modo, pomodoro (empezar / parar), hasta 10 recordatorios, mensaje de texto y «Te extraño» al robot, ánimo, y las notas que Juli recuerda (ver y borrar una o todas).
- Contrato completo de mensajes: `vida-juli/PROTOCOLO-VIDA.md`. En demo, un robot simulado responde.
- Probado el 13-dic con un servidor MQTT local y un robot simulado: config retenida, órdenes, memoria y estado llegan bien. La cabeza todavía no implementa estas órdenes.

## Caras: botón «Enviar a Juli» (13-dic-2026)
- La página `ojos/` manda al robot elegido la última emoción o tarjeta que se tocó, en `julirobot/v1/<robot>/orden`: `{"cmd":"emotion","name":"loving"}` o `{"cmd":"pantalla","tipo":"numero",…,"segundos":8}` (firmware de la cabeza v3 o superior).
- Usa los datos del servidor guardados aquí en «Mis robots» → «Conectado» (o los del ajedrez). Antes de enviar mira `online`: si el robot está apagado, avisa y no manda nada.
- «Hora» manda la hora actual. «Imagen» es un dibujo de muestra y no se puede enviar. El giro de la cabeza es solo vista previa.
- Probado con un servidor MQTT local, no con el robot real.
- La app de iPhone «Juli panel» (`ios/Juli panel/`) muestra `panel/` y `ojos/` en dos pestañas.

## Pruebas del colegio (14-dic-2026)
Tarjeta nueva en «Vida de Juli»: lista de pruebas y entregas (fecha, asignatura, tipo, qué entra), agregar a mano, «Importar una lista» en JSON (la usa la revisión automática de SchoolNet de los domingos) y «Enviar a Juli», que publica la lista **retenida** en `julirobot/v1/<robot>/pruebas`. Máximo 16; no manda las de hace más de 7 días. Muestra «Juli la tiene» cuando el estado del robot trae el mismo `pruebas_ts`. Contrato: `vida-juli/PROTOCOLO-VIDA.md` §9. La lista vive en el navegador y en tu servidor, nunca en este repo.
- Probado el 14-dic con un servidor MQTT local: agregar, importar (descarta filas malas), enviar retenido y «Juli la tiene».
