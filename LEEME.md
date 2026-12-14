# Ajedrez con Juli

App web de ajedrez para que Julieta juegue contra Juli desde el iPhone. Todo está en `index.html`; `manifest.webmanifest` e `icon-*.png` sirven para instalarla en la pantalla de inicio; `vendor/mqtt.min.js` (MQTT.js 5.15.2, licencia MIT) solo se carga para el juego en línea.

El juego de naipes **Pesca con Juli** está en `pesca/` (ver `pesca/LEEME.md`).

## Versión 2 (13-dic-2026)
- **Elegir rival** (Nueva → En este teléfono): para Blancas y Negras se elige Persona, Juli o el Robot de papá. Sirve para papá contra Juli, papá contra su robot, dos personas en el mismo teléfono o robot contra robot. El Robot de papá tiene su propio nombre (en Ajustes), su color naranja y le gusta más capturar y dar jaque.
- **En línea** (Nueva → En línea): uno crea una sala y recibe un código de 6 letras; el otro escribe el código y entra. Cada uno juega desde su casa y el robot de cada casa comenta la partida desde su lado.

## Qué tiene
- Reglas completas: enroque, captura al paso, coronación (eliges la pieza), jaque, jaque mate, ahogado, 50 jugadas, material insuficiente y triple repetición. El generador de jugadas pasa las pruebas "perft" estándar (posición inicial a profundidad 4 = 197 281, Kiwipete, etc.).
- Motor propio (alfa-beta con tablas de posición), 4 niveles: Principiante, Fácil, Medio, Difícil (máx. 2,5 s por jugada).
- Tocar pieza → puntos en las casillas posibles. Deshacer, Pista, Nueva partida (elegir color y nivel). La partida se guarda sola en el navegador.
- Cara de Juli con los nombres de emoción de Xiaozhi (happy, thinking, shocked, surprised, winking, loving, sleepy…). Ejemplos: piensa mientras busca jugada, se asusta si pierde la reina, guiña al dar jaque, se duerme tras 1 minuto sin jugar.

## Versión 3 (13-dic-2026)
- **Sonidos** sintetizados con Web Audio, sin archivos: al mover, capturar, dar jaque, enrocar, coronar, ganar, perder y empatar. Se apagan en Ajustes → Sonido y voz.
- **Voz del iPhone** (Web Speech API, sin servidor): los robots dicen sus comentarios en voz alta. Se usa la voz en español que haya, en este orden: es-CL, es-MX, es-US, es-419, es-ES. Juli habla más agudo y el Robot de papá más grave, cada uno con sus propias frases (las del robot de papá son más «robóticas»: «¡Error 404: reina no encontrada!»). Se apaga en Ajustes, y hay un botón «Probar voces». En iOS el audio empieza después del primer toque, y el interruptor de silencio del costado puede callarlo.
- **Tablero**: colores Juli, Madera o Noche, y piezas Dibujadas (SVG propias dentro de la página) o Clásicas (Unicode).

## Versión 4 (13-dic-2026)
- **Más calma:** los mensajes van en cola. Cada cara y cada texto se quedan al menos 2,6 s (más si el texto es largo) y la voz nunca se corta a mitad de frase. Antes de pensar su jugada, el robot espera a terminar de hablar.
- **Nombres:** en *Nueva*, cada jugador que es Persona tiene su nombre (por defecto Julieta y Papá), y los robots lo usan en sus frases. En línea se usa «Mi nombre» de Ajustes.
- **Si alguien se demora:** a los ~5 s de silencio, el robot rival lo molesta («¡Julieta, te estás demorandooo! ¿Qué pasa, tienes miedo?») hasta 4 veces, cada vez más espaciado. Si no hay un robot rival, el robot de la casa da ánimo; en línea comenta que el otro se demora.
- **Muchas frases nuevas** de cada robot, sin repetirse hasta agotar la lista: al empezar, en la revancha, cuando va ganando (+5), cuando va perdiendo, cuando hay remontada, cuando tiene mate en 1 («creo que encontré algo muy bueno…»), cuando siente peligro, y al ganar o perder.

## Versión 5 (13-dic-2026): elegir voz
- En Ajustes → Sonido y voz hay un selector de voz para Juli y otro para el robot de papá, cada uno con su botón «Probar». La elección se guarda en el teléfono.
- «Automática» elige primero las voces **Premium** y después las **Mejoradas** (en es-CL, es-MX, es-US, es-419 y es-ES, en ese orden). Deja fuera las voces de juguete (Eddy, Rocko, Grandpa…) y cambia menos el tono para que no suenen artificiales.
- Para bajar voces mejores en el iPhone: Ajustes → Accesibilidad → Contenido leído → Voces → Español. Elige, por ejemplo, Paulina o Mónica para Juli, o Jorge o Juan para papá, y descarga la versión Mejorada o Premium.

## Versión 6 (13-dic-2026): voz con IA
- En Ajustes → Sonido y voz → **Voz con IA** se pega la dirección de un Cloudflare Worker propio que usa Azure con voces neuronales chilenas (Catalina para Juli y Lorenzo para el robot de papá). Así también los nombres y las jugadas suenan naturales.
- Si falla o no está configurado, se usa la voz del iPhone. Los audios repetidos se guardan en el teléfono.
- El código y los pasos están en `worker/` (`worker.js`, `wrangler.toml` y `LEEME-voz.md`). Costo: US$0 con el plan F0 de Azure (500 mil caracteres al mes).

## Juego en línea: lo que tienes que crear
El enlace de Claude no deja que la página se conecte a otros servidores, así que el juego en línea solo funciona en la app instalada (pasos de abajo).

1. **Servidor MQTT privado y gratis: EMQX Serverless.** HiveMQ Cloud ya no tiene plan gratis: su plan Serverless se cierra el 31-dic-2026 y el Starter cuesta unos US$249 al mes. EMQX Serverless da gratis cada mes 1 millón de minutos de conexión y 1 GB de tráfico, sin tarjeta de crédito. Una partida de 1 hora con dos teléfonos gasta unos 120 minutos, así que sobra.
   - Entra a emqx.com → *Get Started Free* (o *Try Cloud*) y crea la cuenta con tu email.
   - Toca *New Deployment* → **Serverless**. Elige la región más cercana (por ejemplo, US East), deja el **Spend Limit en 0** para que nunca te cobre y ponle un nombre, como `ajedrez-juli`.
   - Dentro del deployment ve a **Access Control → Authentication → Add** y crea un usuario (por ejemplo `familia`) con una contraseña larga. Sin usuario no deja conectarse a nadie, porque no acepta conexiones anónimas.
   - En **Overview** copia la *Connection Address*, que es algo como `xxxxxxxx.ala.us-east-1.emqxsl.com`. El puerto WebSocket seguro es **8084**.
2. **En cada teléfono**, ve a Ajustes → Juego en línea:
   - Mi nombre: «Julieta» o «Papá».
   - Servidor: pega la dirección (`xxxxxxxx.ala.us-east-1.emqxsl.com`). La app la completa como `wss://xxxxxxxx.ala.us-east-1.emqxsl.com:8084/mqtt`.
   - Usuario y contraseña: los del paso anterior. Toca «Probar conexión».
   No uses servidores públicos de prueba: cualquiera podría leer y mandar mensajes.
   Otra opción gratis, si algún día hace falta: un Mosquitto propio, por ejemplo en una Raspberry Pi o en un servidor gratis, pero da más trabajo.
3. **Hospedar la app gratis (GitHub Pages)** para que los dos la abran sin depender del Mac:
   - Crea una cuenta en GitHub y un repositorio (por ejemplo `ajedrez-juli`).
   - Sube todo el contenido de esta carpeta: index.html, manifest.webmanifest, los iconos y la carpeta vendor/.
   - En Settings → Pages, elige la rama `main` y la carpeta `/ (root)`. Te va a dar una dirección del tipo `https://TU-USUARIO.github.io/ajedrez-juli/`.
   - En cada iPhone abre esa dirección en Safari y toca Compartir → «Agregar a pantalla de inicio».
   Con GitHub Pages la app va por https, así que el iPhone no deja que esa misma página hable con el robot por http en la red de la casa. Para los robots de verdad, la app se sirve desde la cabeza del robot (ver abajo).

**Cómo funciona por dentro:** los mensajes van a los temas `juliajz/v1/<CÓDIGO>/state` y `juliajz/v1/<CÓDIGO>/pres/<id>`. `state` es un mensaje retenido con QoS 1 que lleva `{seq, game, moves:[jugadas en formato UCI], seats:{w:{id,name}, b:{id,name}}, by, ts}`. Solo publica quien tiene el turno, cada publicación sube `seq` en 1 y quien recibe vuelve a revisar todas las jugadas con las reglas antes de aceptarlas. Al volver a conectarse, el servidor entrega el último `state` y el tablero se pone al día solo. `pres` (con última voluntad, *last will*) indica si el rival está conectado. Lo probé con un servidor MQTT local y dos iPhone simulados: crear la sala, unirse, jugar, recargar la página a mitad de partida, la revancha, una sala llena y una contraseña mala.

**App nativa (Xcode):** no hace falta por ahora. Si algún día quieres que aparezca en la App Store o mandar avisos de «te toca», se puede envolver esta misma app con una cuenta de Apple Developer.

## Usarla como app de verdad (con conexión al robot)
El enlace de Claude funciona para jugar, pero dentro de Claude el navegador bloquea las conexiones al robot. Para la versión completa:
1. En el Mac, en esta carpeta: `python3 -m http.server 8000`
2. En el iPhone (mismo Wi-Fi), Safari → `http://IP-DEL-MAC:8000`
3. Compartir → "Agregar a pantalla de inicio".
Más adelante se puede servir desde la propia Juli (ver abajo) y así no depende del Mac.

## Lo que necesita el robot (pendiente, no hay hardware todavía)
Con el interruptor "Mandar emociones al robot" encendido y la IP puesta, la app manda en cada evento:

    POST http://<IP>/juli
    Content-Type: text/plain
    {"cmd":"emotion","name":"happy","say":"¡Ñam! Me comí tu caballo.","event":"capture"}

- `name`: una de las 21 emociones de Xiaozhi (mismas que acepta el cuerpo por UART, ver PROTOCOLO.md).
- `say`: frase que la cabeza puede decir con su voz (opcional).
- `event`: new_game, thinking, move, capture, capture_big, check_given, check_received, lost_pawn, lost_piece, lost_big, lost_queen, promotion, castle, hint, undo, idle, wake, game_won_by_player, game_won_by_juli, draw, test.

En la cabeza (Waveshare con Xiaozhi) habría que:
1. Agregar un servidor HTTP (esp_http_server) con la ruta `POST /juli`.
2. Leer el JSON, poner la cara `name` en la pantalla y reenviar por la UART al cuerpo `{"cmd":"emotion","name":"..."}` (el cuerpo ya lo entiende).
3. Opcional: decir `say` con el TTS.
4. Responder `200` con cabecera `Access-Control-Allow-Origin: *`.
5. Ideal: guardar esta app en la flash (SPIFFS/LittleFS) y servirla en `GET /`, así el iPhone abre `http://juli.local/` y no hay problemas de mezcla http/https.

Se usa `text/plain` + `mode:no-cors` para que el navegador no haga una consulta previa (CORS preflight) que el ESP32 tendría que contestar.
