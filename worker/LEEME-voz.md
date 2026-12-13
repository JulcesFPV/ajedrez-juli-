# Voz con IA para Ajedrez con Juli (Azure + Cloudflare Worker)

La app le pide el audio a un servidor pequeño tuyo (un Cloudflare Worker). El Worker guarda la clave de Azure, le pide la voz a Azure y devuelve un MP3. La clave nunca está en la app ni en GitHub.

- Juli: **es-CL-CatalinaNeural** (voz chilena de mujer, un poco más aguda).
- Robot de papá: **es-CL-LorenzoNeural** (voz chilena de hombre, un poco más grave).
- Si el Worker no está configurado o falla 3 veces seguidas, la app vuelve sola a la voz del iPhone.
- Las frases repetidas quedan guardadas en el teléfono y en la caché de Cloudflare, así que no se le vuelven a pedir a Azure.

**Costo esperado: US$0 al mes.** El plan gratis F0 de Azure incluye 500 000 caracteres de voz neuronal al mes. Una partida gasta unos 2 000 a 3 000 caracteres, o sea que alcanza para más de 150 partidas al mes. Con el plan F0, si se acaba el cupo Azure simplemente deja de responder hasta el mes siguiente, no te cobra, y la app usa la voz del iPhone. Cloudflare Workers gratis permite 100 000 solicitudes al día.

## 1. Azure (la voz)
1. Entra a portal.azure.com y crea una cuenta gratis. Para verificar tu identidad te pide una tarjeta, pero con el plan F0 no cobra.
2. Toca **Crear un recurso**, busca **Speech** (Servicios de voz) y toca Crear.
   - Grupo de recursos: crea uno nuevo, por ejemplo `juli`.
   - Región: **East US**.
   - Nombre: por ejemplo `juli-voz`.
   - Plan de tarifa: **Free F0**.
3. Cuando se termine de crear, ve a **Claves y punto de conexión** y copia la **CLAVE 1** y la **Ubicación/Región** (`eastus`).

## 2. Cloudflare (el Worker)
1. Entra a dash.cloudflare.com y crea una cuenta gratis.
2. Ve a **Workers y Pages → Crear → Worker**, ponle de nombre `juli-voz` y toca **Implementar**.
3. Toca **Editar código**, borra todo, pega el contenido de `worker.js` y toca **Implementar**.
4. Ve a **Configuración → Variables y secretos** y agrega:
   - `AZURE_REGION` (texto) = `eastus`
   - `ALLOWED_ORIGINS` (texto) = `https://julcesfpv.github.io`
   - `AZURE_KEY` (**secreto**) = la CLAVE 1 de Azure
   Después toca Implementar.
5. Copia la dirección del Worker, algo como `https://juli-voz.TU-SUBDOMINIO.workers.dev`. Si abres esa dirección terminada en `/salud`, debe decir «Juli voz: OK».

Si prefieres la consola, en esta carpeta: `npx wrangler login`, luego `npx wrangler secret put AZURE_KEY` y por último `npx wrangler deploy`.

## 3. En la app (en cada iPhone)
Abre la app desde https://julcesfpv.github.io/ajedrez-juli-/ y ve a Ajustes → Sonido y voz → **Voz con IA**. Pega la dirección del Worker y toca **Probar**. Desde el enlace de Claude no funciona, porque ahí la página no puede conectarse a otros servidores.

## Protección
- El Worker solo responde a la página de GitHub Pages (`ALLOWED_ORIGINS`).
- Cada texto puede tener como máximo 300 caracteres, y cada IP puede hacer como máximo 40 frases nuevas por minuto (`MAX_PER_MIN`).
- El Worker no guarda ni registra los textos. Solo guarda el audio en la caché de Cloudflare.
- Para cambiar las voces, agrega `VOICE_JULI` o `VOICE_PAPA` con otro nombre de voz de Azure (por ejemplo `es-MX-DaliaNeural` o `es-ES-AlvaroNeural`).
