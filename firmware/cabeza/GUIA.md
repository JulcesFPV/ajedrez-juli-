# Cabeza de Juli: firmware Xiaozhi + enlace con el cuerpo

Versión 6 (pruebas del colegio) · v5: voz y sonidos de las emociones · v4: vida de Juli, modos mascota y estudio · v3: ojos propios + tarjetas + MQTT · 14-dic-2026 · basado en Xiaozhi commit `458be77` (13-dic-2026) y ESP-IDF 6.1.1.
**Estado:** compila sin errores para la 1.75 y la 1.75C, en español. **No se probó en una placa real** (todavía no llegan).

## Qué hace

| Dirección | Qué pasa |
|---|---|
| IA → cuerpo | Cuando la IA pone una cara (happy, sad, thinking…), la cabeza manda `{"cmd":"emotion","name":"happy"}` y el cuerpo hace el gesto de esa emoción. |
| IA → cuerpo | La IA tiene 3 «herramientas» (MCP): `self.robot.gesture` (saludo, baile, chocala, pensando…), `self.robot.stop` y `self.robot.get_body_status`. «Juli, salúdame» hace que la IA llame a `gesture` con `saludo`. |
| Cuerpo → cabeza | Con un evento de sensor (TOUCH, PRESSURE, PROXIMITY, LIFTED, PLACED, SHAKE), la cabeza pone la cara que manda el cuerpo y escribe la frase de A12 en pantalla («Mmm, qué rico.», «¡Chócala!»…). Es local e inmediata, sin internet. |
| Ambos | Latido `{"hb":N}` cada 500 ms. Si el cuerpo se calla 2 s, en la pantalla aparece «Cuerpo desconectado» (y «Cuerpo conectado» cuando vuelve). |

| Apps → robot | El panel de robots y el ajedrez mandan gestos y emociones por MQTT (servidor EMQX privado), o el ajedrez por `POST http://<IP>/juli` en la misma red Wi-Fi. |
| Robot → apps | La cabeza publica en línea/sin conexión, el estado cada 2 s y los eventos del cuerpo. |

| Pantalla | En lugar de los emojis de Xiaozhi se ven **los ojos de Juli** (cian sobre negro, como en Wokwi): una forma para cada una de las 21 emociones, parpadeo, mirar alrededor y cambios suaves. Encima puede mostrar **tarjetas** (texto, número grande, ícono, imagen JPG, temporizador) que vuelven solas a la cara. |

Reglas para que no se enreden:
- No se reenvía `neutral`: Xiaozhi lo pone cada vez que termina de hablar y cortaría los gestos.
- La cara que pidió el cuerpo no se le devuelve (anti-eco), y la misma emoción no se repite antes de 4 s.
- Si Juli está conversando, un evento cambia la cara pero no escribe la frase ni la interrumpe.

## Qué hay en esta carpeta

| Archivo | Para qué |
|---|---|
| `binarios/juli-head-1.75_es_merged.bin` | Firmware listo para grabar, placa **1.75** (sin C). |
| `binarios/juli-head-1.75c_es_merged.bin` | Igual, para la **1.75C**. |
| `juli-head-1.75/` | La placa propia «juli-head» (código fuente, comentado en español). |
| `xiaozhi-juli.patch` | El cambio completo sobre Xiaozhi: la carpeta anterior + 2 entradas en `Kconfig.projbuild` y `CMakeLists.txt` + un «gancho» de 2 líneas en `wifi_board.h/.cc` para la sección «Robot Juli» de la página de configuración. |
| `rol-juli.txt` | El texto de rol de A12 + los modos (§8 de PROTOCOLO-VIDA), para pegar en la consola. |

`vista-previa/index.html` es la misma cara en el navegador: https://claude.ai/artifact/WEjFmrgdsH1jPeYpALw5Cz

En `juli-head-1.75/`, lo que más te interesa es `enlace_cuerpo.cc`: ahí están la tabla de frases, la lista de gestos y la lectura de la UART. `juli_nube.cc` es la parte de MQTT y HTTP. `juli_vida.cc` es la «vida» (modos, rutinas, pomodoro, recordatorios, mensajes, memoria, ánimo) y `sonidos_juli.h` sus 6 sonidos. `reacciones_juli.cc` es la voz y los sonidos de las emociones (v5). `ojos_juli.cc` tiene la tabla de caras (una fila por emoción: tamaño, mirada y párpados) y `pantalla_juli.cc`, las tarjetas. Los ajustes (pines, tiempos) están al final de `config.h`, como una tabla de parámetros.

## 1.75 o 1.75C

Mira la etiqueta de la placa cuando llegue. Si grabas la equivocada no se rompe nada: lo normal es que no suene o no encienda la pantalla. Se vuelve a grabar la correcta.

## Cableado (doc A4)

| Waveshare (conector trasero) | XIAO |
|---|---|
| GPIO17 (TX de la cabeza) | D7 (RX) |
| GPIO18 (RX de la cabeza) | D6 (TX) |
| GND | GND |

115200 baudios, 3.3 V en los dos lados, no hace falta adaptar niveles.

## Grabar (cuando llegue la placa)

Opción fácil, sin instalar nada:
1. Chrome o Edge → https://espressif.github.io/esptool-js/
2. Conectar la Waveshare por USB-C → «Connect» y elegir el puerto. Si no aparece: mantén BOOT, pulsa RESET y suelta BOOT.
3. Dirección **0x0**, archivo `juli-head-1.75_es_merged.bin` (o el de la C) → «Program».
4. Después se configura igual que en A11: red Wi-Fi «Xiaozhi…» → http://192.168.4.1 → código de 6 dígitos en https://xiaozhi.me/console/ .

Opción desde el código (para cambiar cosas):
```sh
git clone https://github.com/78/xiaozhi-esp32 && cd xiaozhi-esp32
git checkout 458be77        # la versión con la que se probó
git apply /ruta/a/xiaozhi-juli.patch
. ~/esp/esp-idf/export.sh   # ESP-IDF 6.1
python scripts/build.py juli/juli-head-1.75 --name juli-head-1.75 --language es-ES
idf.py -p /dev/cu.usbmodemXXXX flash monitor
```
Para la 1.75C, usa `--name juli-head-1.75c`. Cuando salga una versión nueva de Xiaozhi, se aplica el mismo patch. Si algo choca, basta con copiar la carpeta `juli/juli-head-1.75` y repetir a mano los cambios pequeños (están en el patch).

## La pantalla: cara y tarjetas

Funciona por capas:
1. **Fondo: la cara.** Los ojos se dibujan con formas, no con imágenes. Al cambiar de emoción se transforman de a poco. Cuando Juli está en reposo, después de 6 s vuelve sola a la cara neutral y mira alrededor. Si el cuerpo informa el giro de la cabeza (`"servos":[yaw,…]` en su latido, todavía pendiente en el cuerpo v1), los ojos lo siguen.
2. **Tarjeta:** tapa la cara un rato y después vuelve sola.
3. **Arriba:** la barra de estado y los subtítulos de Xiaozhi siguen visibles, también encima de una tarjeta.

| Tarjeta | Ejemplo de orden (MQTT `orden` o `POST /juli`) | Herramienta de la IA |
|---|---|---|
| Texto | `{"cmd":"pantalla","tipo":"texto","titulo":"Juli dice","texto":"¡Hora de la tarea!"}` | `self.screen.show_text` |
| Número grande, estilo reloj (dígitos y `- : . +`) | `{"cmd":"pantalla","tipo":"numero","valor":"2-1","titulo":"Ajedrez","texto":"Ganaste"}` | `self.screen.show_number` |
| Ícono (star, favorite, alarm, music_note, check_circle…) | `{"cmd":"pantalla","tipo":"icono","icono":"star","texto":"¡Muy bien!"}` | `self.screen.show_icon` |
| Imagen JPG de internet (máx. 600 KB) | `{"cmd":"pantalla","tipo":"imagen","url":"https://…/foto.jpg"}` | `self.screen.show_image` |
| Temporizador (suena y dice «¡Tiempo!») | `{"cmd":"pantalla","tipo":"temporizador","segundos":120,"titulo":"Dientes"}` | `self.screen.start_timer` |
| Volver a la cara | `{"cmd":"pantalla","tipo":"cara"}` | `self.screen.show_face` |

Todas aceptan `"segundos"`, que es cuánto dura la tarjeta (por defecto 8; con 0 se queda hasta que la quiten). Por ejemplo, el ajedrez puede mandar el resultado como número al terminar la partida.

**Eventos del cuerpo:** la tabla de reacciones de `enlace_cuerpo.cc` tiene una columna `icono`. De ejemplo, al dar la mano aparece un corazón durante 2 s y después vuelve la cara.

**Todavía no:** fotos desde la microSD (en la 1.75C esos pines los usa la pantalla), PNG, y una hora automática. La IA sí puede mostrar la hora como número.

## Conectar con el panel de robots y el ajedrez (MQTT)

Se usa el mismo servidor EMQX Serverless del ajedrez (ver `app-ajedrez/LEEME.md`). Conviene crear **un usuario aparte para cada robot** en Access Control → Authentication, por ejemplo `robot-juli` y `robot-papa`.

**Dónde se escriben los datos** (no están en el código): en la misma página donde se configura el Wi-Fi.
1. La primera vez que se enciende, o después de decirle «Juli, configura el Wi-Fi», la placa anuncia la red «Xiaozhi…».
2. Conecta el teléfono a esa red y abre http://192.168.4.1 .
3. En la sección **Robot Juli** completa estos datos:
   - Id del robot: `juli` o `papa`, igual que en el ajedrez.
   - Nombre: `Juli`.
   - Servidor MQTT: la *Connection Address* de EMQX, solo la dirección, sin `mqtts://`.
   - Puerto: **8883**. Es MQTT con TLS, no el 8084 de los navegadores.
   - Usuario y contraseña.
4. Guarda. La contraseña después se ve como puntitos: si dejas los puntitos, no cambia. Si dejas el servidor vacío, no se usa MQTT.

Los datos quedan en la memoria del ESP32 (NVS, espacio `juli`), así que sobreviven a apagarla y a grabar otra versión del firmware. Para borrarlos hay que borrar la flash entera.

**Temas** (los mismos de `panel-robots/LEEME.md`, con `<robot>` = juli o papa):

| Tema | Qué hace la cabeza |
|---|---|
| `julirobot/v1/<robot>/online` | Al conectarse publica `{"on":true,"nombre":"Juli"}` (retenido). Si se corta, el servidor publica `{"on":false}` (última voluntad). |
| `julirobot/v1/<robot>/estado` | Cada 2 s y al cambiar algo: `{"hb":N,"state":"EN_GESTO","gesture":"feliz","emotion":"happy","cuerpo":true}` (retenido). Todavía no manda `servos`, porque el cuerpo v1 no informa sus ángulos. |
| `julirobot/v1/<robot>/evento` | Reenvía tal cual cada evento del cuerpo, por ejemplo `{"event":"TOUCH","where":"cabeza"}`. |
| `julirobot/v1/<robot>/orden` | Escucha `{"cmd":"gesture","action":"saludo"}`, `{"cmd":"emotion","name":"happy","say":"…"}` y `{"cmd":"anim",…}`. |

**El ajedrez sin internet:** la cabeza también atiende `POST http://<IP-de-la-cabeza>/juli` con el mismo JSON que manda el ajedrez. La cara se pone en la pantalla y en el cuerpo, y la frase `say` aparece escrita en la pantalla. Todavía no la dice en voz alta, porque Xiaozhi no tiene voz local. La IP aparece en el monitor serie como `HTTP listo: POST http://…/juli`. Ojo: si el ajedrez está en GitHub Pages (https), el iPhone no deja llamar a una dirección http. En ese caso hay que usar MQTT.

**Animaciones (`anim`):** la cabeza ya las parte en líneas cortas para la UART, como pide el LEEME del panel, pero el cuerpo v1 todavía no las entiende y responde con un error.

**¿Choca con Xiaozhi?** No. Xiaozhi tiene su propio cliente MQTT, con su servidor y sus datos en el espacio NVS `mqtt`. El de Juli es otro cliente aparte, con otro identificador (`julirobot-<robot>-xxxx`) y su espacio `juli`. Lo único que comparten es la memoria: es una conexión segura (TLS) más. Por eso el MQTT de Juli corre con prioridad baja, por debajo del audio.

## Vida de Juli: modos mascota y estudio (v4)

Implementa la parte de la cabeza de `vida-juli/PROTOCOLO-VIDA.md` (§7). Está en `juli_vida.cc`.

| Qué | Cómo lo hace la cabeza |
|---|---|
| Hora | La que pone Xiaozhi al conectarse + zona de Chile (con horario de verano). Sin hora: modo mascota, sin rutinas ni recordatorios. |
| Config | Escucha `julirobot/v1/<robot>/config` (retenido), la guarda en la memoria (NVS `juli_vida`) y la usa aunque no haya internet. |
| Modo del día | `auto`: lunes a viernes dentro de las clases = estudio; el resto, mascota. A mano (panel u orden `modo`) dura hasta que el calendario cambie. |
| Despertar | Manda el modo al cuerpo + gesto `despertar`. Al primer toque, acercarse o conversación del día: buenos días y pregunta por las notas de hoy. |
| Dormir | 15, 10 y 5 min antes: `bostezo` (la primera vez lo dice). A la hora: cuerpo en modo noche, cara dormida, ronquido suave. |
| Estudio | En el horario de estudio el cuerpo pasa a modo foco y Juli ofrece un pomodoro. |
| Pomodoro | Temporizador en pantalla, a la mitad gesto `animo`, al final campanita + `celebrar` y luego la pausa. Lo pide la IA (`self.juli.pomodoro`) o el panel. |
| Recordatorios | Según la config. Nunca de noche; en un pomodoro esperan al final del foco. Frase + `saludo` + campanita + tarjeta. |
| Mensajes / te extraño | Hasta 3 mensajes guardados; se entregan cuando está despierta y sin foco. Tomarle la mano 3 s (HOLD) manda «te extraño» al otro robot. De noche solo late el corazón LED y lo cuenta en la mañana. |
| Memoria | La IA anota con `self.juli.memoria.anotar` (rechaza direcciones, colegio, claves, teléfonos, correos), lee con `self.juli.memoria.leer`. Máx. 30 notas. El panel las ve y borra (`mem_listar`, `mem_borrar`). |
| Ánimo | Alegría y energía 0–100 → corazón LED (más alegre = late más rápido; triste = azul; cansada = respira) y cara de reposo (feliz, normal o triste). |
| Pruebas del colegio (v6) | Escucha `julirobot/v1/<robot>/pruebas` (retenido; lo manda el panel o la revisión de SchoolNet). La recuerda al empezar el estudio (1 a 3 días antes) o a las 19:00 del día anterior, desea suerte el mismo día y luego pregunta cómo le fue. La IA tiene `self.juli.pruebas`. Detalle en `PROTOCOLO-VIDA.md` §9. |
| Sonidos | 6 sonidos propios sintetizados (bostezo, ronquido, latido, mensaje, campanita, celebrar). `"sonidos": false` los apaga. |

**Cómo habla sola:** le pasa a la IA un texto como si la hubieran llamado, por ejemplo `[aviso] Recuérdale a Julieta...: ¡Hora de tomar agua!`, solo cuando no está conversando. Ese texto no se muestra en pantalla. La última línea de `rol-juli.txt` le explica a la IA qué hacer con los `[aviso]`.

Además de la v3, el estado ahora trae `modo`, `fase`, `alegria`, `energia`, `pomo`, `pomos_hoy` y `msj_pend`, y hay eventos nuevos `MENSAJE`, `POMODORO`, `RUTINA` y `RECORDATORIO`. La orden `voz` (mensajes de voz) responde «llega en la fase 2».

## Voz y sonidos de las emociones (v5)

Cuando a Juli le pasa algo, reacciona en tres capas: un **sonido** corto al tiro (local, sin internet), una **cara** y una **frase** que inventa la IA en vivo con su voz. No hay voz grabada: la cabeza le manda a la IA un `[aviso]` con la situación y una idea al azar, y ella lo dice con sus palabras.

| Qué pasa | Sonido | Cara | ¿Habla la IA? | Idea de frase (una al azar) |
|---|---|---|---|---|
| La sacuden (1.ª vez) | mareo | mareada | siempre | «¡Ay, estoy mareada! Todo me da vueltas.» |
| 2.ª sacudida en 30 s | quejido | confundida | siempre | «¡Ya po, me vas a desarmar!» |
| 3.ª o más | llanto | llorando | siempre | «Buaaa… estoy mareadísima… ya se me pasa, jiji.» |
| La sacuden dormida | quejido | con sueño | siempre | «Cinco minutitos más… zzz…» |
| Se cae (nuevo en el cuerpo) | golpe + llanto | llorando | siempre | «¡Auch! Me caí… ¿me levantas?» |
| La paran después de caerse | cariño | feliz | siempre | «¡Gracias! Eres mi heroína.» |
| La toman en el aire | volar | sorprendida | 4 de cada 10 | «¡Wiii, estoy volando!» |
| Cosquillas en la barriga | risa | riendo | 5 de cada 10 | «¡Jajaja, cosquillas no!» |
| Caricia en la cabeza | risita | (la del cuerpo) | 1 de cada 4 | «¡Me encantan los cariñitos!» |
| Le dan la mano | cariño | (la del cuerpo) | 3 de cada 10 | «Tu mano es mi lugar favorito.» |
| Brazos, espalda, alguien se acerca | sorpresa / cariño | (la del cuerpo) | no | — |

Además, si la cara cambia mientras Juli está callada (la cambió el cuerpo, el panel o su ánimo), suena el efecto de esa cara: feliz → risita, riendo → risa, triste → suspiro, llorando → llanto, enojada → quejido, sorprendida → sorpresa, enamorada → cariño, mareada → mareo.

Reglas: la IA solo habla si Juli está callada, no está en un pomodoro de foco y pasaron 15 s desde su última reacción hablada (caerse y las sacudidas repetidas se saltan esa espera). Durmiendo solo reacciona a sacudidas y caídas. Mientras conversa no suenan efectos encima de su voz; para eso la IA tiene la herramienta `self.juli.sonido` (risa, llanto, sorpresa…). Se apaga desde la config de la vida: `"reacciones": "voz" | "sonido" | "no"`, y `"sonidos": false` apaga todos los sonidos.

Dónde está: `reacciones_juli.cc` (las dos tablas, fáciles de editar), `sonidos_reacciones.h` (los 10 sonidos, generados con `sonidos-reacciones/generar.py`; para cambiarlos se edita el script y se vuelve a correr). El rol (`rol-juli.txt`) tiene una línea nueva «Reacciones»: hay que volver a pegarlo en la consola de xiaozhi.me. En la vista previa **Ojos de Juli** está la sección «Voz y sonidos» para oírlas.

## Rol de Juli (personalidad)

El rol **no va en el firmware**: se guarda en el servidor. En https://xiaozhi.me/console/ → tu agente (el dispositivo de Julieta) → configurar rol → pega `rol-juli.txt` → idioma español → guardar. Después reinicia la placa o empieza una conversación nueva.
[Pendiente] Comprobar que la consola acepte el texto entero (≈1100 caracteres).

Las herramientas `self.robot.*` no se configuran: la placa se las informa al servidor al conectarse. Sí conviene que el rol diga que tiene cuerpo (ya lo dice la última frase).

## Palabra de activación

Por ahora es **«Hi, ESP»**. Xiaozhi no trae una en español, y «Hola Juli» exige entrenar un modelo propio. También se puede despertar con un clic en el botón BOOT. Hay otras en inglés (Alexa, Jarvis, Sophia…): se eligen al compilar con `--wake-word`.

## Probar por partes

1. **Solo la cabeza:** que hable en español (A11). En el monitor serie debe salir `Enlace con el cuerpo listo (UART1 TX=17 RX=18)`.
2. **Cabeza + XIAO:** en el Monitor Serie del XIAO deben llegar los latidos y, cuando la IA hable, líneas como `{"cmd":"emotion","name":"happy"}`.
3. **Cuerpo → cara:** escribe `feliz` en el Monitor Serie del XIAO. La cabeza debe poner cara feliz.
4. **Gestos por voz:** «Juli, salúdame», «Juli, baila».
5. **Sensores:** toca la cabeza. Debe aparecer «Mmm, qué rico.» y la cara relajada.
6. **Watchdog:** desconecta el cable TX del XIAO. A los 2 s debe aparecer «Cuerpo desconectado».

## Opción experimental: contarle los eventos a la IA

**Desde la v5 ya no hace falta:** las reacciones con voz de arriba hacen esto mismo, mejor y con límites. Déjalo en 0.

En `config.h`, `JULI_EVENTOS_A_LA_IA 1` hace que, si Juli está en reposo, también le diga a la IA, por ejemplo, «Me acaban de acariciar la cabeza», para que conteste con voz. Usa la misma vía que la palabra de activación, y no sé si el servidor de xiaozhi.me lo toma como una frase del usuario. Además gasta conversación cada vez que la tocan. Por eso viene apagado.

## Lo que solo se valida con la placa en la mano

- Que la Waveshare comprada sea la 1.75 o la 1.75C, y que GPIO17/18 estén realmente libres (A2 dice que comparten pista con un GPS no montado).
- Que la UART funcione con el cable real: ruido, largo del cable por el cuello, mensajes de arranque del XIAO.
- Que la IA de xiaozhi.me realmente use `self.robot.gesture` cuando se lo piden en español, y que mande emociones en cada respuesta.
- Que los tiempos se sientan bien: 4 s de anti-repetición, gestos cortados por la siguiente emoción.
- Que las frases con tildes y «¡» se vean bien con la fuente de la pantalla.
- Que el servidor de xiaozhi.me tome bien los `[aviso]` de las reacciones (que diga la frase y no «aviso»), y que el efecto de sonido no se corte cuando empieza a hablar.
- Calibrar la caída en el cuerpo (`MPU_EJE_ARRIBA`, `CAIDA_GRADOS`) con el robot armado.
- MQTT con el EMQX real: certificado TLS, usuario y contraseña, última voluntad, y que el panel vea el estado.
- Que dos conexiones seguras al mismo tiempo (Xiaozhi + EMQX) no dejen sin memoria a la placa ni corten el audio.
- `POST /juli` desde el iPhone en la red de la casa.
- Ojos y tarjetas en la AMOLED real: colores, si se ve fluido (25 cuadros/s, solo se redibuja la zona de los ojos), si los ojos quedan bien dentro del círculo y si se nota algún parpadeo de la pantalla.
- Que una imagen JPG de internet se baje y se vea bien mientras Juli habla (memoria).
- Que los íconos agrandados ×4 y el número de respaldo con letras se vean nítidos.
- Vida de Juli: que xiaozhi.me acepte los textos `[aviso] ...` y que Juli los diga con su voz (si no, se verá la tarjeta y sonará, pero no hablará).
- Que la hora llegue bien al conectarse y que los cambios de hora de Chile funcionen.
- Que los 6 sonidos sintetizados suenen bien (volumen, que no saturen el parlante).
- Que el «te extraño» llegue al otro robot y que el panel vea los campos nuevos del estado.
- Que la IA use de verdad `self.juli.estado` y la memoria como pide el rol.
