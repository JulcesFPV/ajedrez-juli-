# Protocolo UART cuerpo (XIAO ESP32S3) ↔ cabeza (Waveshare / Xiaozhi)

Versión 3 · 13-dic-2026 · implementado en `src/protocolo.cpp`, `src/modo.cpp` y `src/corazon.cpp` (cuerpo). Lo nuevo de la v3 está en la sección «v3: modos y corazón» al final.

## Capa física
- UART **115200 8N1**, lógica 3.3 V, GND común.
- Cuerpo TX = XIAO **D6 (GPIO43)** → Waveshare **GPIO18** (RX). Cabeza TX = Waveshare **GPIO17** → XIAO **D7 (GPIO44)** (RX).
- Por D6 (UART0) el XIAO saca los **mensajes de arranque de la ROM**. El receptor debe ignorar las líneas que no sean JSON válido.
- Formato: **una línea de texto por mensaje**, terminada en `\n` (se acepta `\r\n`). Solo ASCII imprimible. Máximo 120 caracteres (si una línea es más larga, el cuerpo la descarta).
- Sin CRC, secuencia ni reintentos en la v1 (el documento maestro, parte B §7, los deja como pendientes).

## Cabeza → cuerpo
| Mensaje | Efecto |
|---|---|
| `{"cmd":"emotion","name":"happy"}` | El cuerpo hace el gesto de esa emoción. **No** responde con `{"emotion":...}` (para evitar un bucle). |
| `{"cmd":"gesture","action":"wave","speed":50}` | Gesto por nombre. `speed` se ignora en la v1. |
| `{"emotion":"happy"}` | Igual que `cmd:emotion`. |
| `happy` (texto plano) | También se acepta, igual que en el Monitor Serie. |
| `{"hb":N}` | Latido de la cabeza. Solo renueva el watchdog. |

El cuerpo toma el valor de la **primera** clave que encuentre en este orden: `name`, `action`, `emotion`. El valor se pasa a minúsculas.

**Nombres aceptados:**
- Las 21 emociones de Xiaozhi: `neutral happy laughing funny sad angry crying loving embarrassed surprised shocked thinking winking cool relaxed delicious kissy confident sleepy silly confused`.
- Gestos propios: `reposo feliz triste sorpresa saludo baile caricia chocala chocala_izq mano timida volando mareada aburrida enojada pensando dormida confundida carino orgullosa guino`.
- Otros: `wave`, `dance`, `parar` / `stop` (vuelve a reposo).

Las órdenes de la cabeza tienen la prioridad más alta (9), así que interrumpen cualquier gesto.

## Cuerpo → cabeza
| Mensaje | Cuándo |
|---|---|
| `{"status":"ok","action":"feliz","completed":false}` | ACK: la orden fue aceptada y empezó. `action` es el nombre **del gesto**, no el de la emoción. |
| `{"status":"ok","action":"feliz","completed":true}` | El gesto terminó (después vuelve solo a reposo). |
| `{"status":"error","action":"xyz","msg":"desconocido"}` | Nombre desconocido o JSON sin `name`/`action`/`emotion`. |
| `{"event":"TOUCH","where":"cabeza"}` | Evento de sensor (ver tabla). |
| `{"emotion":"happy"}` | La cara que la cabeza debe mostrar cuando el gesto lo inició el cuerpo (un sensor, el USB o el aburrimiento). |
| `{"hb":N,"state":"REPOSO","modo":"mascota"}` | Latido cada **500 ms**. `state` puede ser `REPOSO`, `EN_GESTO` o `VOLVIENDO`; `modo` (v3) es el modo actual del cuerpo. |

Una orden ignorada por prioridad no tiene respuesta en la UART (solo sale un registro por USB).

### Eventos (el cuerpo manda `event` y luego `emotion`)
| event | where | Gesto del cuerpo | emotion enviada | Frase sugerida (doc A12) |
|---|---|---|---|---|
| TOUCH | cabeza | caricia | relaxed | «Mmm, qué rico.» |
| TOUCH | espalda | carino | loving | — |
| TOUCH | barriga | baile | laughing | — |
| TOUCH | brazo_izq / brazo_der | chocala_izq / chocala | surprised | «¡Chócala!» |
| PRESSURE | mano | mano | loving | «¡Me estás dando la mano!» |
| PROXIMITY | frente | timida | embarrassed | «¡Ah! Hola, no te vi llegar.» |
| LIFTED | base | volando | shocked | «¡Estoy volando! Bájame despacito.» |
| PLACED | base | feliz | happy | — |
| SHAKE | torso | mareada | silly | «¡Ay, me estás moviendo!» |
| HOLD (v3) | mano | carino | loving | «te extraño»: la cabeza lo manda al otro robot |
| FALL (v3) | torso | triste | sad | «¡Auch! Me caí…» (la cabeza pone llanto y la IA pide ayuda) |
| RIGHTED (v3) | torso | feliz | happy | «¡Gracias por levantarme!» |
| (sin actividad, según modo) | — | aburrida | sleepy | — |

Cuando un sensor se activa, el cuerpo **siempre** manda `event`. Solo manda `emotion` y el ACK si el gesto fue aceptado.

**Prioridades:** levantar, sacudir, caerse o pararse = 3, touch o presión = 2, proximidad = 1. Un evento solo interrumpe un gesto de prioridad menor.

**Tiempos de espera:** touch 1.5 s por sensor, presión 2 s, sacudida 3 s, proximidad 5 s.

## Watchdog
- El cuerpo manda su latido cada 500 ms, aunque la cabeza no haya hablado nunca.
- Si la cabeza mandó **alguna línea** y después pasan **2 s** sin ninguna, el cuerpo hace `parar` (vuelve a reposo) una sola vez. Cuando vuelve a llegar una línea, el cuerpo sigue normal.
- Recomendación para la cabeza: mandar `{"hb":N}` cada 500 ms y considerar el cuerpo perdido si pasan 2 s sin su latido.

## Pendiente (v2)
Número de secuencia e ID, CRC16, reintentos, deduplicación, versión del protocolo, y bloquear movimientos durante una OTA (doc parte B §7).

## v3: modos y corazón (doc maestro A14)

### Cabeza → cuerpo
| Mensaje | Efecto | Respuesta |
|---|---|---|
| `{"cmd":"modo","v":"mascota"}` | Cambia el modo: `mascota`, `estudio`, `foco` o `noche`. Opcional `"aburre":600` (segundos hasta aburrirse; 0 = nunca). | `{"status":"ok","action":"modo","completed":true}` |
| `{"cmd":"corazon","m":"latido","c":"ff3060","bpm":70,"b":60,"s":0}` | Corazón LED. `m` = `apagado`, `fijo`, `latido`, `respira`, `arcoiris`. `c` color RRGGBB, `bpm` 20–180, `b` brillo 0–100 (escalado al tope de `config.h`, 25 %), `s` > 0 = efecto temporal de s segundos y vuelve al anterior. Campos omitidos = se mantienen. | `{"status":"ok","action":"corazon","completed":true}` |
| `{"cmd":"gesture","action":"te_extrano"}` | Gestos nuevos: `bostezo`, `despertar`, `sueno`, `celebrar`, `te_extrano`, `mensaje`, `animo`, `reposo_noche`. | ACK normal |

Todas caben en 120 caracteres. Desde el Monitor Serie también vale escribir `modo noche`.

### Qué cambia con cada modo
| Modo | Aburrimiento | Sensores | Reposo | Corazón por defecto |
|---|---|---|---|---|
| `mascota` | 3 min (`ABURRIDA_MS`) | normal | de pie | latido rosado 60 bpm |
| `estudio` | 10 min (`ABURRIDA_ESTUDIO_MS`) | normal | de pie | latido rosado más tenue |
| `foco` | nunca | ignora la proximidad (no manda gesto, sí el evento); barriga hace cariño en vez de bailar | de pie | respira verde suave |
| `noche` | nunca | touch, presión y proximidad: solo `sueno` (se acomoda); levantar, dejar y sacudir reaccionan normal | `reposo_noche` (cabeza abajo) | respira azul muy tenue |

- Al pasar a `noche` hace `dormida` y se queda en `reposo_noche`. Al salir de `noche` vuelve a `reposo`.
- El cuerpo arranca en `mascota`. La cabeza debe mandarle el modo al conectarse y cada vez que cambie.
- Efectos de corazón propios de algunos gestos: `te_extrano` late rojo rápido 10 s, `celebrar` arcoíris 4 s, `mensaje` rosado 6 s, `mareada` naranja 3 s.

### Eventos nuevos
| event | where | Cuándo | Gesto del cuerpo |
|---|---|---|---|
| HOLD | mano | La presión de la mano dura 3 s seguidos (`MANO_LARGA_MS`) | `carino` (prioridad 3) |

### Caída (FALL / RIGHTED) – v3, 14-dic
- FALL: el eje «arriba» del MPU6050 (`MPU_EJE_ARRIBA`, `MPU_SIGNO_ARRIBA` en config.h) se inclina más de `CAIDA_GRADOS` (55°) durante `CAIDA_MS` (1 s) y Juli está quieta (`CAIDA_QUIETA_G`). Así no confunde «tirada en la mesa» con «en la mano».
- RIGHTED: después de una caída, vuelve a menos de `PARADA_GRADOS` (30°) durante `PARADA_MS` (1,5 s).
- LIFTED ahora pide 400 ms seguidos de piso lejos y estar derechita: al caerse, el ToF de abajo mira de lado y antes lo tomaba como «la levantaron».
- `diag` muestra `incl=` (grados) y `CAIDA`. **[CALIBRAR]** con el robot armado: acostarla de lado y mirar `incl`.
