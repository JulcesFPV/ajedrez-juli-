#!/usr/bin/env python3
# =====================================================================
#  generar.py  –  Sonidos cortos de las reacciones de Juli
#
#  Son efectos sintetizados (estilo robot, sin voz grabada y sin derechos
#  de terceros): la VOZ de Juli la pone la IA en vivo. Aquí solo van la
#  risita, el llanto, el mareo, etc.
#
#  Uso:  python3 generar.py            (necesita numpy y ffmpeg)
#  Salen:
#    wav/<nombre>.wav          fuente
#    ogg/<nombre>.ogg          OGG/Opus 16 kHz mono 60 ms  (para el ESP32)
#    mp3/<nombre>.mp3          MP3 (para la vista previa en el navegador)
#    ../juli-head-1.75/sonidos_reacciones.h   arreglos C++ para el firmware
#    sonidos.js                los mismos mp3 en base64 para la vista previa
# =====================================================================
import base64
import os
import subprocess
import wave

import numpy as np

SR = 16000
AQUI = os.path.dirname(os.path.abspath(__file__))
rng = np.random.default_rng(7)


def t_de(dur):
    return np.arange(int(SR * dur)) / SR


def voz(f, amp, vib_hz=0.0, vib=0.0, brillo=0.35):
    """Tono 'de robot simpático': fundamental + 2 armónicos, con vibrato.
    f y amp son arreglos (envolventes) del mismo largo."""
    n = len(f)
    t = np.arange(n) / SR
    f = f * (1 + vib * np.sin(2 * np.pi * vib_hz * t))
    fase = 2 * np.pi * np.cumsum(f) / SR
    s = np.sin(fase) + brillo * np.sin(2 * fase) + brillo * 0.4 * np.sin(3 * fase)
    return s * amp


def env(n, ataque=0.01, caida=0.05):
    a = np.ones(n)
    na, nc = int(SR * ataque), int(SR * caida)
    if na:
        a[:na] = np.linspace(0, 1, na)
    if nc:
        a[-nc:] *= np.linspace(1, 0, nc)
    return a


def silencio(dur):
    return np.zeros(int(SR * dur))


def ruido(dur, lp=0.2):
    """Ruido suavizado (para sollozos y golpes)."""
    x = rng.standard_normal(int(SR * dur))
    y = np.zeros_like(x)
    for i in range(1, len(x)):
        y[i] = y[i - 1] + lp * (x[i] - y[i - 1])
    return y / (np.max(np.abs(y)) + 1e-9)


def silaba(f0, f1, dur, vib_hz=0, vib=0, ataque=0.008, caida=0.04, brillo=0.35):
    n = int(SR * dur)
    f = np.linspace(f0, f1, n)
    return voz(f, env(n, ataque, caida), vib_hz, vib, brillo)


# ---------------- Los sonidos ----------------
def risita():          # «ji-ji-ji» corto: feliz, caricia, vergüenza
    partes = []
    for i, f in enumerate([1250, 1350, 1300, 1200]):
        partes += [silaba(f, f * 0.85, 0.075, 18, 0.03), silencio(0.05)]
    return np.concatenate(partes)


def risa():            # «ja-ja-ja-ja» más larga: cosquillas, laughing
    partes = []
    fs = [900, 1000, 950, 1050, 980, 920, 860, 800]
    for i, f in enumerate(fs):
        partes += [silaba(f * 1.1, f * 0.8, 0.09, 22, 0.04, brillo=0.5), silencio(0.045)]
    return np.concatenate(partes)


def llanto():          # «buaaa» temblando + dos sollozos: crying, caída
    n = int(SR * 1.2)
    f = np.concatenate([np.linspace(620, 760, n // 4), np.linspace(760, 480, n - n // 4)])
    a = env(n, 0.06, 0.25)
    buaa = voz(f, a, 7, 0.06, brillo=0.6)
    sollozo = []
    for _ in range(2):
        m = int(SR * 0.12)
        s = ruido(0.12, 0.35) * env(m, 0.01, 0.08) * 0.35
        s += silaba(700, 820, 0.12, 0, 0, 0.005, 0.06) * 0.4
        sollozo += [silencio(0.08), s]
    return np.concatenate([buaa] + sollozo)


def suspiro():         # «aaay» que baja: sad
    n = int(SR * 0.9)
    f = np.linspace(560, 330, n)
    a = env(n, 0.12, 0.4) * 0.8
    s = voz(f, a, 4, 0.02, brillo=0.25)
    s += ruido(0.9, 0.25) * a * 0.12            # aire
    return s


def mareo():           # «uuuiiiuuu» que se tambalea y baja: sacudida, silly
    n = int(SR * 1.4)
    t = np.arange(n) / SR
    vel = 5.0 - 2.5 * t / t[-1]                  # cada vez más lento
    fase = 2 * np.pi * np.cumsum(vel) / SR
    f = 700 - 180 * t / t[-1] + 220 * np.sin(fase)
    return voz(f, env(n, 0.03, 0.3), 0, 0, brillo=0.3)


def sorpresa():        # «¡oop!» que sube: surprised, proximidad
    return np.concatenate([silaba(480, 1500, 0.18, 0, 0, 0.005, 0.05, 0.4), silencio(0.02),
                           silaba(1500, 1450, 0.06, 0, 0, 0.003, 0.04, 0.4) * 0.6])


def quejido():         # «hmm-hmp» grave: angry, la despiertan
    return np.concatenate([silaba(300, 260, 0.16, 30, 0.04, 0.01, 0.05, 0.9), silencio(0.07),
                           silaba(320, 220, 0.22, 30, 0.05, 0.01, 0.1, 0.9)])


def carino():          # «uu-uuuh» suave hacia arriba: loving, mano, la levantan del suelo
    return np.concatenate([silaba(520, 600, 0.22, 5, 0.02, 0.05, 0.08, 0.2), silencio(0.04),
                           silaba(700, 900, 0.45, 5, 0.025, 0.05, 0.25, 0.2)])


def volar():           # «wiiii» que sube: la levantan
    n = int(SR * 0.85)
    f = 600 * (3.0 ** (np.arange(n) / n))
    return voz(f, env(n, 0.03, 0.2), 9, 0.03, brillo=0.3)


def golpe():           # «pum» + «boing» que baja: se cae
    m = int(SR * 0.18)
    t = np.arange(m) / SR
    pum = np.sin(2 * np.pi * 110 * t) * np.exp(-t * 25) + ruido(0.18, 0.15) * np.exp(-t * 40) * 0.5
    n = int(SR * 0.45)
    t2 = np.arange(n) / SR
    f = 500 * np.exp(-t2 * 2.2) * (1 + 0.15 * np.sin(2 * np.pi * 14 * t2) * np.exp(-t2 * 3))
    boing = voz(f, env(n, 0.005, 0.2) * 0.7, brillo=0.3)
    return np.concatenate([pum, silencio(0.05), boing])


SONIDOS = {
    "risita": risita, "risa": risa, "llanto": llanto, "suspiro": suspiro,
    "mareo": mareo, "sorpresa": sorpresa, "quejido": quejido, "carino": carino,
    "volar": volar, "golpe": golpe,
}


def guardar_wav(ruta, x):
    x = x / (np.max(np.abs(x)) + 1e-9) * 0.85
    pcm = (x * 32767).astype(np.int16)
    with wave.open(ruta, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())


def main():
    for d in ("wav", "ogg", "mp3"):
        os.makedirs(os.path.join(AQUI, d), exist_ok=True)
    h = [
        "// =====================================================================",
        "//  sonidos_reacciones.h  –  Efectos cortos de las reacciones de Juli",
        "//  (risita, llanto, mareo...). OGG/Opus 16 kHz mono, 60 ms.",
        "//  GENERADO por firmware-cabeza/sonidos-reacciones/generar.py: no editar",
        "//  a mano. La voz de Juli NO está aquí: la pone la IA en vivo.",
        "// =====================================================================",
        "#pragma once",
        "#include <string_view>",
        "",
        "namespace sonidos_reacciones {",
    ]
    js = ["// GENERADO por firmware-cabeza/sonidos-reacciones/generar.py", "const SONIDOS_JULI = {"]
    for nombre, fn in SONIDOS.items():
        wavp = os.path.join(AQUI, "wav", nombre + ".wav")
        oggp = os.path.join(AQUI, "ogg", nombre + ".ogg")
        m4ap = os.path.join(AQUI, "mp3", nombre + ".mp3")
        guardar_wav(wavp, fn())
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wavp, "-ar", "16000", "-ac", "1",
                        "-c:a", "libopus", "-b:a", "24k", "-frame_duration", "60",
                        "-application", "audio", "-map_metadata", "-1", oggp], check=True)
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wavp, "-ar", "22050", "-ac", "1",
                        "-c:a", "libmp3lame", "-b:a", "48k", "-map_metadata", "-1", m4ap], check=True)
        datos = open(oggp, "rb").read()
        h.append(f"alignas(4) inline const unsigned char k_{nombre}[{len(datos)}] = {{")
        for i in range(0, len(datos), 20):
            h.append("    " + ",".join(f"0x{b:02x}" for b in datos[i:i + 20]) + ",")
        h.append("};")
        cap = nombre.capitalize()
        h.append(f"inline const std::string_view {cap}{{reinterpret_cast<const char*>(k_{nombre}), "
                 f"sizeof(k_{nombre})}};")
        h.append("")
        b64 = base64.b64encode(open(m4ap, "rb").read()).decode()
        js.append(f'  {nombre}: "data:audio/mpeg;base64,{b64}",')
        print(f"{nombre:9s} ogg {len(datos):5d} B")
    h += ["}  // namespace sonidos_reacciones", ""]
    js += ["};", ""]
    open(os.path.join(AQUI, "..", "juli-head-1.75", "sonidos_reacciones.h"), "w").write("\n".join(h))
    open(os.path.join(AQUI, "sonidos.js"), "w").write("\n".join(js))


if __name__ == "__main__":
    main()
