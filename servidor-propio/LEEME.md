# CHIPO con servidor propio (rama `servidor-propio`)

Chipo habla con **tu** servidor en la nube (Oracle Always Free) en vez de con xiaozhi.me.
Cerebro: Muse Ember 1.1 gratis (OpenRouter). Oído: Whisper de Groq (gratis). Voz: Microsoft Edge (gratis).
Tu Chipo actual (rama `main`) no se toca.

> Aviso: esta configuración está escrita pero **sin probar**. Los nombres exactos de las claves salen de la config
> oficial de xiaozhi-esp32-server; si el servidor se queja al arrancar, `docker logs xiaozhi-esp32-server` dice qué clave falla.

## 1. Cuentas gratuitas
1. Oracle Cloud (Always Free): crear la cuenta (pide tarjeta solo para verificar). Elegir como región de origen una cercana, por ejemplo Madrid.
2. OpenRouter: crear cuenta y clave en https://openrouter.ai/keys (sin tarjeta).
3. Groq: crear cuenta y clave en https://console.groq.com (sin tarjeta).

## 2. Máquina de Oracle
1. Crear una instancia **Always Free** (forma `VM.Standard.A1.Flex` ARM, 1-2 CPU y 6 GB bastan, o `VM.Standard.E2.1.Micro`). Ubuntu 22.04. Si dice "sin capacidad", reintentar otro día/hora.
2. En la red de la instancia (Security List / Ingress Rules) abrir los puertos TCP **8000** y **8003**.
3. En la propia máquina: `sudo iptables -I INPUT -p tcp --dport 8000 -j ACCEPT && sudo iptables -I INPUT -p tcp --dport 8003 -j ACCEPT` (Ubuntu de Oracle trae el cortafuegos cerrado).
4. Instalar Docker: `curl -fsSL https://get.docker.com | sudo sh`

## 3. Arrancar el servidor
```
git clone https://github.com/liderlyjr/CHIPO && cd CHIPO && git checkout servidor-propio && cd servidor-propio
cp data/.config.yaml.example data/.config.yaml
nano data/.config.yaml        # IP pública y las 2 claves
sudo docker compose up -d
sudo docker logs -f xiaozhi-esp32-server
```
Comprobar desde el navegador: `http://TU_IP_PUBLICA:8003/xiaozhi/ota/` debe responder con un texto del servidor.

## 4. Poner a Chipo a usar tu servidor (sin grabar a mano)
Chipo se actualiza solo desde las Releases de GitHub, y eso no depende del servidor de XiaoZhi. Por eso:
1. Cuando el servidor responda en el paso 3, escribir su dirección en el archivo `servidor-propio/OTA_URL`
   (`http://TU_IP_PUBLICA:8003/xiaozhi/ota/`).
2. Fusionar el PR de la versión **0.7.28**. GitHub compila y publica la Release, y Chipo se actualiza por OTA.
   La dirección se compila dentro del firmware (CONFIG_OTA_URL).
Hasta que no haya servidor y dirección, **no se fusiona**: si se hiciera antes, Chipo se quedaría sin voz.

## 5. Volver atrás (también por OTA)
Dejar `servidor-propio/OTA_URL` vacío, subir `VERSION` (0.7.29) y fusionar: sale una Release nueva con el servidor de
XiaoZhi y Chipo la instala solo. No hace falta grabar nada a mano, porque el actualizador mira GitHub, no el servidor.
(Si el servidor propio no responde, Chipo sigue pudiendo actualizarse igual.)

## Notas
- Habla en claro (http/ws, sin cifrar): vale para probar. Cuando funcione, activar `auth.enabled: true` con la MAC de Chipo.
- Los modelos gratuitos de OpenRouter tienen límites por minuto y por día.
- La clave de OpenRouter/Groq va solo en `.config.yaml` del servidor, nunca en este repositorio (`.gitignore` ya lo evita).
