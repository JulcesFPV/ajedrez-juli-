// Juli voz IA: recibe un texto corto y devuelve audio MP3 hecho con Azure Speech.
// La clave de Azure vive solo aquí (variable secreta AZURE_KEY), nunca en la app.
// Variables: AZURE_KEY (secreta), AZURE_REGION (ej. eastus), ALLOWED_ORIGINS (ej. https://julcesfpv.github.io)
// Opcionales: VOICE_JULI, VOICE_PAPA (nombres de voz de Azure), MAX_PER_MIN (por IP, 40 por defecto).
// No guarda ni registra los textos.

const VOICES = {
  juli: { name: 'es-CL-CatalinaNeural', pitch: '+6%', rate: '+4%' },
  papa: { name: 'es-CL-LorenzoNeural', pitch: '-4%', rate: '0%' },
};
const MAX_LEN = 300;
const hits = new Map(); // límite simple por IP (por instancia del Worker)

const xml = (t) => t.replace(/[<>&'"]/g, (c) => ({ '<': '&lt;', '>': '&gt;', '&': '&amp;', "'": '&apos;', '"': '&quot;' }[c]));

function cors(origin, allowed) {
  const h = { 'Vary': 'Origin' };
  if (origin && allowed.includes(origin)) {
    h['Access-Control-Allow-Origin'] = origin;
    h['Access-Control-Allow-Methods'] = 'GET, OPTIONS';
    h['Access-Control-Max-Age'] = '86400';
  }
  return h;
}
const reply = (body, status, headers) => new Response(body, { status, headers: { 'Content-Type': 'text/plain; charset=utf-8', ...headers } });

function limited(ip, max) {
  const now = Date.now();
  const a = (hits.get(ip) || []).filter((t) => now - t < 60000);
  a.push(now);
  hits.set(ip, a);
  if (hits.size > 5000) hits.clear();
  return a.length > max;
}

export default {
  async fetch(request, env, ctx) {
    const url = new URL(request.url);
    const allowed = String(env.ALLOWED_ORIGINS || '').split(',').map((s) => s.trim()).filter(Boolean);
    const origin = request.headers.get('Origin') || '';
    const ch = cors(origin, allowed);

    if (request.method === 'OPTIONS') return new Response(null, { status: ch['Access-Control-Allow-Origin'] ? 204 : 403, headers: ch });
    if (url.pathname === '/' || url.pathname === '/salud') return reply('Juli voz: OK', 200, ch);
    if (url.pathname !== '/tts' || request.method !== 'GET') return reply('No encontrado', 404, ch);
    if (!ch['Access-Control-Allow-Origin']) return reply('Origen no permitido', 403, ch);
    if (!env.AZURE_KEY || !env.AZURE_REGION) return reply('Falta configurar AZURE_KEY o AZURE_REGION', 500, ch);

    const who = url.searchParams.get('v') === 'papa' ? 'papa' : 'juli';
    const text = (url.searchParams.get('t') || '').replace(/\s+/g, ' ').trim();
    if (!text || text.length > MAX_LEN) return reply('Texto vacío o demasiado largo', 400, ch);

    // Caché de Cloudflare: la misma frase no se vuelve a pedir a Azure.
    const cache = caches.default;
    const key = new Request(`https://cache.juli/${who}/${encodeURIComponent(text)}`);
    const hit = await cache.match(key);
    if (hit) {
      const r = new Response(hit.body, hit);
      for (const [k, v] of Object.entries(ch)) r.headers.set(k, v);
      return r;
    }

    const ip = request.headers.get('CF-Connecting-IP') || 'x';
    if (limited(ip, Number(env.MAX_PER_MIN) || 40)) return reply('Demasiadas solicitudes, espera un minuto', 429, ch);

    const v = { ...VOICES[who] };
    if (who === 'juli' && env.VOICE_JULI) v.name = env.VOICE_JULI;
    if (who === 'papa' && env.VOICE_PAPA) v.name = env.VOICE_PAPA;
    const lang = v.name.slice(0, 5);
    const ssml = `<speak version="1.0" xml:lang="${lang}"><voice name="${v.name}"><prosody pitch="${v.pitch}" rate="${v.rate}">${xml(text)}</prosody></voice></speak>`;

    const az = await fetch(`https://${env.AZURE_REGION}.tts.speech.microsoft.com/cognitiveservices/v1`, {
      method: 'POST',
      headers: {
        'Ocp-Apim-Subscription-Key': env.AZURE_KEY,
        'Content-Type': 'application/ssml+xml',
        'X-Microsoft-OutputFormat': 'audio-24khz-48kbitrate-mono-mp3',
        'User-Agent': 'juli-voz',
      },
      body: ssml,
    });
    if (!az.ok) return reply(`Azure respondió ${az.status}`, 502, ch);

    const audio = await az.arrayBuffer();
    const res = new Response(audio, {
      status: 200,
      headers: { 'Content-Type': 'audio/mpeg', 'Cache-Control': 'public, max-age=31536000, immutable', ...ch },
    });
    ctx.waitUntil(cache.put(key, new Response(audio, { headers: { 'Content-Type': 'audio/mpeg', 'Cache-Control': 'public, max-age=31536000, immutable' } })));
    return res;
  },
};
