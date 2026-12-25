
## 0.7.6

- Fluidez: la pantalla usa dos franjas DMA (dibuja una mientras se envía la otra). Si no cabe en RAM interna, vuelve sola a una franja (como XiaoZhi original). No medido en la placa.
- Menú y panel: cada app tiene un icono propio (80x80, solo alfa, teñido con el color de la app) generado con `scripts/gen_icons.py` en lugar del círculo de color.
- Ejes: bola de gravedad y giro lateral del horizonte con el signo comprobado en la placa (0.7.5).

## 0.7.7

- Panel de modos: el paso de página ya no depende del gesto de LVGL (no funcionaba en el panel); se mide el desplazamiento del dedo. Los puntitos también cambian de página al tocarlos. Cuadrícula más pequeña para que no tape los puntos.
- Bola de gravedad: izquierda/derecha invertido (arriba/abajo ya estaba bien).
- Pizarra: una pulsación que empieza poco después de soltar y cerca del último punto continúa el trazo (antes salían puntos sueltos). Causa probable: el controlador táctil entrega el dedo en movimiento como soltar+pulsar. No comprobado en la placa.

## 0.7.8

- Pizarra a rayitas: hipótesis nueva. El sensor de movimiento y el táctil comparten el bus I2C; con el IMU leyéndose cada 20-40 ms, algunas lecturas del táctil se pierden y salen huecos. Al abrir la pizarra, el menú o el panel, el IMU deja de leer el bus y se reanuda al cerrar. No comprobado en la placa.

## 0.7.9 — cara más fluida
- Medido en host (tests/host/measure_face.cpp, píxeles repintados por paso): Escuchando repintaba el 14 % de la pantalla en cada fotograma porque el halo pulsaba cambiando de tamaño y opacidad en cada paso. Ahora el halo cambia en escalones de 6 px / 6 %: baja a ~8 %.
- Sin medir en la placa: la fluidez real hay que confirmarla en el dispositivo.

## 0.7.10 — Pizarra con trazos rápidos
- Con el dedo a velocidad normal el controlador táctil entrega pocos puntos y entre muestras el dedo recorre más de 90 px, así que cada muestra empezaba un punto nuevo. La ventana para unir trazos pasa a 220 ms / 240 px.
- Medido en PC (tests/host/measure_face.cpp, ahora con tiempo de CPU): pintar la cara cuesta ~0,1 ms por paso en PC en el peor estado, y quitar los degradados no cambia nada; el lag de la cara no viene del dibujo de LVGL. Falta un registro serie en la placa para localizarlo.

## 0.7.11 — CHIPO lite
- Interruptor `CHIPO_LITE` (components/chipo_face/include/chipo_features.h). En 1 (por defecto) solo arrancan: cara + XiaoZhi, nivel, gravedad, horizonte, pizarra, modos de hora (hora, noche, pomodoro, temporizador, cronómetro), ajustes (pulsación larga: mantiene la placa despierta con un temporizador en marcha) y las actualizaciones OTA. No se inician: clima, modo conducción, Home Assistant, dados/moneda/lámpara, mascota, recordatorios, sonidos ambiente, escenas. El lanzador y el panel solo muestran lo que está activo.
- Para restaurar todo: `CHIPO_LITE 0`. Nada del código se ha borrado. La versión completa sigue publicada como v0.7.10.
- Nivel de pie: con CHIPO de pie (o apoyado en un lateral) el nivel muestra una barra que marca la horizontal del mundo respecto al borde más cercano, con los grados; verde al nivelar. Plano sigue siendo la burbuja.

## 0.7.12 — nivel de pie calibrable y sentido corregido
- La barra del nivel de pie giraba al revés (derecha inclinaba a la izquierda): ahora gira en contra de la inclinación y queda paralela al horizonte real.
- Tocar la pantalla con CHIPO de pie (o apoyado en un lateral) calibra el nivel de pie: el ángulo actual pasa a ser el cero. Plano sigue calibrando la burbuja. Se reinicia al volver a abrir el nivel.

## 0.7.13 — nivel de pie sin salto de 90°
- En el vídeo de la placa la barra saltaba de horizontal a vertical al pasar de unos 45° (cambiaba de borde de referencia). Ahora la barra gira siempre contra el giro completo de la pantalla y queda paralela al horizonte real en todo el recorrido; el número sigue siendo el error respecto al borde más cercano, y se pone verde al nivelar.

## 0.7.14 — el ángulo del nivel de pie ya no se reinicia a 45°
- El número era el error respecto al borde más cercano, así que bajaba al pasar de 45°. Ahora muestra el giro total (0° de pie, 90° de lado, hasta 180°) y la barra se pone verde cuando cualquier borde queda nivelado.

## 0.7.15 — nivel de pie: el número vuelve a 0 de lado
- A petición del usuario, el número del nivel de pie es el error respecto al borde más cercano: 0° de pie, sube hasta 45° y vuelve a 0° cuando CHIPO queda apoyado de lado (como el iPhone). La barra sigue el horizonte real sin saltos.

## 0.7.16 — menos trabajo con las apps cerradas
- Al cerrar una app ya se libera todo (lienzo, horizonte, menú), el acelerómetro vuelve a su ritmo normal y la cara se vuelve a dibujar. Nuevo: con nada abierto y nada desvaneciéndose, el temporizador de CHIPO TOOLS pasa de 20 a 4 pasos por segundo.
- Los temporizadores, el pomodoro y el reloj de mesa siguen corriendo en segundo plano a propósito (si no, no sonarían); "Parar" en el panel los apaga.

## 0.7.17 — cara pixel art (solo ojos)
- Con el perfil lite, la cara son solo dos ojos de bloque en píxeles grandes (cuadrícula de ~14 px a 480×480): sin pupilas, boca, cejas, mejillas ni halos. Todo se ajusta a la cuadrícula, así que la pantalla solo se repinta cuando un ojo se mueve una celda entera.
- Estados: reposo (lila, parpadeo, mirada), escuchando (cian), pensando (entrecerrados + tres puntos), hablando (los ojos se aplastan una celda al ritmo de la voz), error (rojo), dormido (rayas). Las caras felices o dormidas pasan a rayas.
- Repintado medido en PC (px por paso): reposo ~5000, escuchando ~800 (antes ~18700), pensando ~450 (antes ~13800), hablando ~3300.
- La cara original sigue en el código: `CHIPO_FACE_PIXEL 0` en components/chipo_face/include/chipo_features.h (el interruptor `CHIPO_LITE` ahora vive ahí también).

## 0.7.18 — ojos un 15 % más grandes y el reloj de mesa ya no atenúa la pantalla
- Los ojos del modo pixel son un 15 % más grandes (crecen hacia fuera, con el hueco central igual, y con tope de ancho para que los dos ojos quepan en el panel). Sigue todo en la cuadrícula. Repintado en reposo ~7000 px/paso (antes ~5000).
- Arreglo: con CHIPO tumbado de lado como reloj de mesa (modo hora), el ahorro de pantalla bajaba el brillo al 40 % a los 90 s y al 15 % a los 5 min, y parecía apagado. Ahora el reloj de mesa cuenta como actividad y no atenúa. El modo noche sigue atenuándose como antes.

## 0.7.19 — ojos pixel otra vez al tamaño de la 0.7.17
- A petición del usuario, los ojos vuelven al tamaño de antes (factor 1,0). Se mantiene el arreglo del reloj de mesa de la 0.7.18. El factor sigue en `kPixelEyeScale` (chipo_face.cpp) por si se quiere probar otro tamaño.

## 0.7.20 — modo conducción en pixel art
- CHIPO DRIVE vuelve a estar activo en el perfil lite: por voz («Chipo, vámonos») y desde el panel de modos (deslizar desde arriba → Drive).
- Estética pixel: gafas de bloque (lentes azul marino con franja de atardecer y brillo, marco dorado), sol hecho de cinco barras, horizonte cian plano, rayas del carril y líneas de velocidad en bloques que saltan de celda, y volante de bloques con un marcador que se desliza por el aro.
- Reacciona al coche: curvas (marcador del volante y rayas de la carretera), frenada (las gafas bajan una celda y la carretera se frena), aceleración (la carretera corre más y salen más líneas de velocidad) y baches (las gafas saltan una celda y la carretera da un salto).
- Para no repintar la pantalla entera, en conducción la cara no se mueve (solo la elevación fija) y los ojos se ocultan bajo las gafas opacas. Repintado medido en PC: crucero ~1700 px/paso, curvas ~1900; los saltos de bache y frenada cuestan unos 50–90 mil px durante un par de pasos.

## 0.7.21 — el modo conducción pixel se ve vivo
- Problema: en crucero la escena casi no cambiaba (parecía estática) y, además, tras 2 minutos tranquilos la cara pasaba a "dormido" aun en conducción.
- Ahora: en conducción nunca se duerme; la carretera y las líneas de velocidad corren con la velocidad (cuatro filas de rayas), un brillo recorre las lentes de las gafas, y el volante oscila suavemente además de seguir las curvas.
- Las gafas ya no saltan de celda con curvas ni baches (eso provocaba un repintado de pantalla completa de vez en cuando); las reacciones se ven en carretera, rayas, sol y volante. Repintado medido en PC: crucero ~1800 px/paso, curvas ~2000, baches/frenadas ~1300, peor paso ~3500 (sin repintados completos).

## 0.7.22 — modo Drive también reacciona en la mano
- El modo Drive solo reaccionaba a movimientos de coche y ignoraba a propósito los hechos con la mano, así que en la mesa parecía que no respondía.
- Ahora, si CHIPO está en la mano o aún no tiene una posición de montaje, inclinarlo hacia un lado hace la curva (volante y carretera) y sacudirlo da un bache. En el coche, ya montado, sigue funcionando igual que antes.

## 0.7.24 — modo mano completo y Pomodoro que no se quita
- Arreglo: el reloj de BUDDY solo se mantenía visible con un temporizador normal; con el Pomodoro (o el cronómetro en marcha) volvía la cara a los 6 s. Ahora los números se quedan mientras corra cualquiera de los tres.

### Modo mano: aceleración, frenada y baches (antes planeado como 0.7.23)
- En la mano, empujarlo hacia delante (o hacia atrás) con un tirón rápido da aceleración (o frenada), y una sacudida más suave de lo anterior da bache. Inclinar sigue haciendo la curva. En el coche montado no cambia nada.

## 0.7.25 — apagado en reposo a la hora, no a los 5 minutos
- Causa del "se apaga solo": con batería y sin nada en marcha, el temporizador de ahorro de XiaoZhi atenuaba la pantalla a los 60 s y apagaba la placa (PMIC) a los 5 min. Con USB no ocurría.
- Ahora sigue atenuando a los 60 s, pero solo se apaga tras 1 hora sin que haya nada en marcha (temporizador, Pomodoro, alarma, reloj de mesa, Drive, conversación…) y con batería. Con USB nunca se apaga.

## 0.7.26 — modo Drive con la pantalla hacia arriba (plano)
- Antes el modo coche solo aceptaba el aparato vertical (soporte); plano no aprendía el eje delante/atrás y no reaccionaba a acelerar ni frenar.
- Ahora acepta también postura plana (pantalla arriba o abajo): al quedarse quieto un segundo aprende la gravedad, y el primer empujón al arrancar desde parado le dice hacia dónde es "adelante" (cualquier dirección del plano). Después reconoce aceleración, frenada, curvas y baches. Probado en PC en cuatro orientaciones planas; sin probar aún en coche real.

## 0.7.29 — diseño pixel en todas las pantallas, más fluidez y fallos corregidos
(La 0.7.28 está reservada por el PR #60, servidor propio, sin fusionar.)

**Diseño**
- Un solo estilo: bloques sobre negro puro, violeta oscuro para las superficies y la fuente pixel Jersey 10 (OFL) con acentos y eñes. Ya no salen cuadraditos ni textos cortados.
- Las emociones cambian la forma de los ojos: arcos (contento), corazones, párpado caído (triste), ceño (enfadado), pupila (sorprendido). Los ojos en reposo son los mismos.
- Reloj, temporizador y Pomodoro con números de bloques grandes y una fila que se va vaciando. Panel con acceso a Ajustes y "Parar todo". Ajustes: barras que se tocan o arrastran. Pizarra negra con cinco colores y borrar, usable hasta las esquinas.

**Fluidez** (medido en PC, tiras de 480x20 como la placa; no son tiempos de la placa)
- Horizonte: de 3,9 a 0,36 millones de px/s. Aparición del reloj: de 3,1 a 0,44 millones de px/s y unas 20 veces menos CPU. Nivel: de 0,49 a 0,28.
- Los ojos se deslizan de 2 en 2 px a 30 pasos/s en vez de saltar de 14 en 14.
- Los ojos vuelven a mirar alrededor y a seguir el dedo: en la cara pixel eso lo hacían las pupilas, que no se ven. Ahora se desliza el ojo entero.
- Textos, colores y opacidades solo se tocan si cambian. Pizarra: un trazo rápido se repinta entero (antes podía dejar huecos) y no se ralentiza tras 1.000 puntos.

**Fallos corregidos**
- Apagado con algo en marcha: pasado el primer minuto de reposo, XiaoZhi dejaba de mirar si había actividad; un reloj, temporizador o Drive iniciado con el dedo se apagaba igualmente. Tocar la pantalla cuenta ahora como uso.
- Las actualizaciones esperan a que no haya temporizador, Pomodoro, alarma, modo noche ni Drive.
- La alarma se guarda y sobrevive a un reinicio.
- "¿Qué hora es?" enseñaba el cronómetro si se había usado; "cancela" y "Parar" no lo paraban.
- Drive: si se salía marcha atrás (o con el volante girado, en plano), acelerar y frenar quedaban cambiados todo el viaje. Ahora la primera curva lo corrige. También funciona si se activa con el coche ya en marcha (unos 8 s para situarse). En la mano y plano, "adelante" es hacia la parte de arriba de la pantalla.

**Sin probar en la placa ni en un coche.**

## 0.7.30 — vuelve mareado y molesto tras caerse, y sitio libre en el firmware
**Animación al caerse**
- Al resbalar mira hacia donde cae. Al ponerlo derecho vuelve mareado (2,6 s): ojos verdes en espiral que giran, uno sube mientras el otro baja, y estrellas alrededor. Después se enfada (2,6 s): ceño, temblor de rabia, mirada de reojo hacia el lado de la caída y humo a los dos lados.
- Si se cae otra vez antes de 45 s, el enfado dura más y tiembla más (hasta tres niveles). Un golpe de menos de 0,35 s no cuenta. No aplica en Drive.
- Causa de que antes no se notara: tras una caída solo pasaba a "aliviado", casi igual que en reposo en la cara de bloques, y su mareo era una línea.

**Espacio en la partición de la app (4032 KB)**
- Fuera el diccionario inglés de esp-sr (libflite_g2p, unos 595 KB): solo convertía tres frases fijas en fonemas al arrancar. Los fonemas van guardados, sacados de esa misma librería en el emulador (`.github/workflows/g2p.yml`).
- Fuera del perfil lite: 11 iconos (69 KB) y los sonidos de ambiente, juegos y murmullos que no usa (unos 125 KB). En el perfil completo siguen.
- Quedan como posibles recortes: fuente de respaldo de XiaoZhi (254 KB) y página de configuración Wi-Fi sin comprimir (138 KB).
- Cada compilación imprime ahora qué ocupa cada parte ("What takes the space").
- La fuente del reconocedor y el umbral no cambian. Falta comprobar en la placa que despierta igual con "Chipo".

## 0.7.31 — tarda más en dormirse y hora en AM / PM
- La pantalla sigue a brillo completo 30 min sin hablarle ni tocarlo; después se duerme y baja al 40 %, sin oscurecerse más. Antes XiaoZhi la bajaba al 20 % tras 1 min, la cara se dormía a los 2 min y a los 5 min quedaba al 15 %, que parecía apagada.
- El apagado sigue siendo tras 1 h de reposo con batería.
- Hora de 12 horas con AM / PM en bloques en el reloj (derecho y tumbado), el modo noche y la alarma; en texto, en la franja de hora, la alarma y los recordatorios.
- **Sin probar en la placa**: legibilidad y consumo de batería con la pantalla encendida más tiempo.

## 0.7.32 — la hora del menú sale derecha
- Menú > Hora: el reloj sale derecho y se queda hasta que se toca la pantalla. Antes salía girado, como si Chipo estuviera tumbado, y un toque no lo cerraba.
- Si se tumba, la hora gira; al ponerlo de pie vuelve a salir derecha.
- Con el gorro de Navidad puesto, la hora de la cara baja junto a la temperatura (el gorro la tapaba).
- Temperatura: si no se puede descargar se reintenta cada minuto (antes, un solo intento a los 20 s de encender y otro a los 30 min); con dato, se renueva cada 10 min.
- **Sin probar en la placa.**

## 0.7.33 — batería rediseñada, y gira con el reloj
- Batería de cuatro bloques con el número en bloques, como el reloj. Cargando: un rayo, y parpadea el bloque que se está llenando. Verde cargando, ámbar baja, roja y parpadeando casi vacía.
- Con Chipo tumbado gira igual que la hora y queda centrada encima (antes se quedaba de lado en la esquina). En el modo noche se atenúa.
- Con el gorro de Navidad baja debajo de la cara; mientras habla se esconde para no tapar los subtítulos.
- Igual que antes, solo se ve cargando o con batería baja.
- **Sin probar en la placa.**

## 0.7.34 — todo en bloques, el clima vuelve y más fluidez
- **Temperatura**: no salía porque el perfil ligero (0.7.11) no arrancaba el módulo del clima. El reintento de la 0.7.32 no podía arreglarlo. Ahora arranca siempre.
- Pantalla del clima nueva: fondo negro, números y dibujos en bloques que se mueven, horas en AM / PM, tildes. Se abre por voz o tocando la temperatura.
- En pixel art: iconos de los menús, gorro de Navidad, bigote, corazones, chispas, lágrimas, «zzz» y la bola de gravedad.
- Fluidez (medido en un PC, 0.7.33 -> 0.7.34): chispas 4,10 -> 0,13 Mpx/s repintados; corazones 25 -> 3,4 ms de CPU por segundo; abrir el clima 9,1 -> 0,5. Ya nada gira capas ni funde la pantalla entera. Los menús entran bloque a bloque.
- Los dibujos se guardan como texto (unos 20 KB) en vez de imágenes de 6,4 KB cada una, y se quitan tres fuentes Montserrat.
- **Sin probar en la placa**: la descarga del clima junto al resto (memoria interna) y la fluidez real.
