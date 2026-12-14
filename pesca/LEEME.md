# Pesca con Juli

Juego de naipes Pesca (Go Fish) para el iPhone: https://julcesfpv.github.io/ajedrez-juli-/pesca/

Todo está en `index.html`. Usa la misma cara, voces y Worker de voz que el ajedrez.

## Reglas
- Dos jugadores, 52 cartas, 7 para cada uno. El resto queda «en el mar».
- En tu turno pides un número que tengas en la mano. Si el otro tiene, te da todos los de ese número y juegas otra vez.
- Si no tiene, vas a pescar una carta. Si sale justo el número que pediste, juegas otra vez.
- Cuatro cartas del mismo número forman un grupo. Hay 13 grupos y gana quien junta más.
- Si te quedas sin cartas en tu turno, sacas una del mar y sigues.

## Qué tiene
- Rivales: Juli, el robot de papá u otra persona en el mismo teléfono (la app tapa las cartas entre turnos).
- Cuando el robot pide, tú contestas «Sí, toma» o «¡Ve a pescar!». Si te equivocas, te avisa con cariño.
- Niveles: en Fácil el robot casi no se acuerda de lo que pediste, en Medio se acuerda a menudo y en Difícil siempre. Nunca mira tus cartas.
- Pista, reglas, sonidos, voz y partida guardada en el teléfono.
- Los naipes son dibujos propios: cada número tiene su animal del mar.
- Robots de verdad: usa el mismo `POST http://IP/juli` del ajedrez (ver el LEEME principal). Eventos: new_game, ask, give, go_fish, got, fishing, lucky, miss, group, refill, check_hand, tease, hint, idle, resume, game_won_by_player, game_won_by_juli, game_over.

## A distancia
- Nueva → A distancia: uno crea la sala y recibe un código de 6 letras, y el otro lo escribe en su teléfono. Cada uno ve solo su mano y contesta las preguntas del otro.
- Usa el mismo servidor EMQX del ajedrez (Ajustes → Juego en línea). Si el ajedrez ya tiene los datos en ese mismo navegador o app, Pesca los toma solos. Cada app de iPhone guarda los suyos, así que ahí se escriben una vez.
- **El servidor, el usuario y la contraseña no van en este repositorio**, porque es público. Se guardan solo en cada teléfono.
- Por dentro: tema `juliajz/v1/P-<CÓDIGO>/state`, retenido y con QoS 1, con `{v, seq, game, seats, G, act, by}`. Publica solo quien hace la jugada y `seq` sube de a 1. `pres/<id>` indica si el otro está conectado. El mensaje lleva la mesa completa: alguien que mire los datos del servidor podría ver las cartas.

## App de iPhone
El proyecto de Xcode está en `ios/Juli pesca/`. Abre esta página, así que las mejoras llegan solas. Si lo bajas de GitHub, elige tu equipo en Signing & Capabilities antes de darle a ▶.
