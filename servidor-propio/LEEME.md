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

## 4. Compilar el firmware de prueba
GitHub → Actions → **Build CHIPO firmware** → Run workflow → rama **servidor-propio** → en `ota_url` poner
`http://TU_IP_PUBLICA:8003/xiaozhi/ota/` → descargar el artefacto y grabarlo como siempre (ESPTool-JS).
Es la versión **0.90.0**: más alta que la de `main` a propósito, para que Chipo no se "actualice" solo de vuelta al servidor de XiaoZhi.

## 5. Volver atrás
Grabar a mano con ESPTool-JS el firmware de `main` (la última Release `vX.Y.Z`, o la compilación de `main`). Con el
firmware de `main` Chipo vuelve a xiaozhi.me. Esta rama no publica Releases ni se fusiona con `main`.

## Notas
- Habla en claro (http/ws, sin cifrar): vale para probar. Cuando funcione, activar `auth.enabled: true` con la MAC de Chipo.
- Los modelos gratuitos de OpenRouter tienen límites por minuto y por día.
- La clave de OpenRouter/Groq va solo en `.config.yaml` del servidor, nunca en este repositorio (`.gitignore` ya lo evita).
