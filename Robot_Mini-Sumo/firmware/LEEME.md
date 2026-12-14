# Cargar el código en la ESP32 (Arduino IDE)

Robot v2 de LHDT · Los Hombres de las Tabernas. Placa: **ESP32-S3-DevKitC-1 N16R8**.

Hay dos programas. Se cargan **por orden**:

| # | Carpeta | Para qué |
|---|---------|----------|
| 1 | [`prueba_hardware_v2/`](prueba_hardware_v2/) | Comprobar sensores, batería, módulo ST4RT y cada motor, con el robot levantado. |
| 2 | [`sumo_lhdt_v2/`](sumo_lhdt_v2/) | El programa de combate. |
| — | [`control_wifi_v2/`](control_wifi_v2/) | Conducir el robot a mano desde el PC o el móvil por WiFi (para probar y practicar). |

Los dos compilan sin errores ni avisos con `arduino-cli` y el paquete `esp32` 4.0.0 de Espressif (comprobado el 13/12/2026). **No se han probado en el robot real**: eso lo hacéis vosotros con el paso 3.

---

## 1. Preparar Arduino IDE (solo la primera vez)

1. Instala **Arduino IDE 2** desde arduino.cc.
2. **Archivo → Preferencias → "URLs adicionales de gestor de placas"**, pega:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
3. **Herramientas → Placa → Gestor de placas**, busca **esp32** e instala **"esp32 by Espressif Systems"** (la última, 3.x o 4.x).
   No confundir con "Arduino ESP32 Boards", que es otro.
4. La librería de los sensores de distancia (**VL53L0X de Pololu**) ya va dentro de cada carpeta
   (`VL53L0X.h` y `VL53L0X.cpp`): **no hace falta instalar ninguna librería**.
5. Elige la placa: **Herramientas → Placa → esp32 → ESP32S3 Dev Module**.
6. En el menú **Herramientas**, deja así estas opciones (el resto como venga):

   | Opción | Valor |
   |---|---|
   | USB CDC On Boot | **Enabled** (si no, el Monitor Serie no muestra nada) |
   | Flash Size | 16MB (128Mb) |
   | PSRAM | OPI PSRAM |
   | Upload Mode | UART0 / Hardware CDC |

## 2. Conectar y cargar

1. La DevKit tiene **dos USB-C**. Usa el que pone **USB** (el USB nativo del ESP32-S3), no el que pone UART/COM.
   (Con el de UART también se carga, pero entonces hay que poner "USB CDC On Boot: Disabled" para ver los mensajes.)
2. **Herramientas → Puerto**: elige el que aparece al enchufar (COMx en Windows, /dev/ttyACM0 en Linux).
3. Abre la carpeta del programa (Archivo → Abrir → `prueba_hardware_v2/prueba_hardware_v2.ino`). Los `.h` de la carpeta se abren solos como pestañas.
4. Pulsa **Subir** (la flecha →).

**Si la carga falla** ("Failed to connect", "No serial data received" o el puerto desaparece):
mantén pulsado **BOOT**, pulsa y suelta **RST**, suelta **BOOT** y vuelve a pulsar Subir.
Cuando termine, pulsa **RST** una vez para que arranque el programa.
En este modo el puerto puede cambiar de número: vuelve a elegirlo en Herramientas → Puerto.

**Si el Monitor Serie no muestra nada:**
1. Tras subir, pulsa **RST** en la DevKit. Luego **cierra y vuelve a abrir** el Monitor Serie (al reiniciar, el USB se desconecta un momento).
2. Si sigue sin salir nada, usa el **otro USB-C (UART/COM)**, pon **USB CDC On Boot: Disabled**, vuelve a subir y elige el puerto nuevo (en Linux `/dev/ttyUSB0` o `/dev/ttyACM1`).
3. En Linux, si el puerto se "pierde", el programa ModemManager puede estar interfiriendo: `sudo systemctl stop ModemManager`.

## 3. Prueba de hardware (con el robot levantado)

**Ruedas en el aire** (robot sobre un bote) y **batería conectada** (los motores van con la batería, no con el USB;
la placa lleva un diodo para poder tener los dos a la vez).

1. Carga `prueba_hardware_v2`.
2. Abre **Herramientas → Monitor Serie** a **115200** baudios. Pulsa RST para ver los mensajes del arranque.
3. Comprueba:
   - **I2C**: primero no debe aparecer nada; después **0x30** y **0x31**, y "VL53L0X izquierdo: OK derecho: OK".
     Si sale FALLO, revisa cables SDA/SCL/3V3/GND/XSHUT de ese sensor.
   - **Bat**: con la batería cargada, entre 7,0 y 8,4 V. Compáralo con un polímetro.
     Ojo: lleváis un **L7805** en lugar del LM2940. El 7805 necesita unos 2 V de margen, así que con la batería
     por debajo de ~7 V los 5 V bajan. Cargad la batería antes de cada combate.
   - **Suelo**: pon un papel negro y uno blanco bajo cada QRE1113. Sobre blanco la tensión tiene que ser
     **claramente más baja** que sobre negro. Apunta los dos valores: el umbral fijo (`UMBRAL_FIJO_MV` en
     `sumo_lhdt_v2.ino`, 1500 mV) tiene que quedar entre medias.
   - **Dist**: acerca la mano a cada sensor. El número (mm) debe bajar. Sin nada delante sale 8190 o más.
     Comprueba que el **izquierdo** es de verdad el de la izquierda.
   - **ST4RT**: sin orden, `S=0`. Con la orden de inicio del mando del profesor, `S=1 -> COMBATE`.
     Con la orden de parada, `S=0` y (si el módulo se comporta como el de referencia de p1r.se) `K=0`. Si no cambia nada, revisad el orden de los pines del módulo en J8.
4. Motores: escribe en la caja de texto de arriba del Monitor Serie y pulsa Enter:
   - `1` rueda izquierda adelante, `2` atrás; `3` rueda derecha adelante, `4` atrás; `a` las dos adelante.
   - Cada orden mueve 1 s al 40 % y para.
   - Si una rueda va al revés, cambia su signo (`SIGNO_IZQ` o `SIGNO_DER`, de 1 a -1 o al revés) **en los dos
     programas**, vuelve a cargar la prueba y repite hasta que con `a` las dos vayan hacia delante.
   - Si ninguna rueda se mueve: ¿está la **batería** conectada y el **fusible** puesto? Con solo el USB los motores no tienen corriente.
     Al arrancar, la prueba dice si el PWM de cada motor está "OK".
   - Si una rueda no se mueve: revisa su clema y el módulo TB6612. Con un polímetro, mientras se mueve:
     VM ≈ batería, VCC ≈ 3,3 V, STBY ≈ 3,3 V.

## 4. Cargar el programa de sumo

1. Abre `sumo_lhdt_v2/sumo_lhdt_v2.ino`, pon los `SIGNO_IZQ` / `SIGNO_DER` que te salieron en la prueba y súbelo.
2. Al arrancar, el robot **no se mueve**: espera la orden de inicio del módulo ST4RT.
3. Con la orden de inicio: calibra los sensores de suelo sobre el negro del dohyo (tarda ~1 ms) y empieza.
4. Con la orden de parada: frena 0,3 s y apaga los motores hasta que se reinicie (como pide el reglamento).

### Practicar sin mando (botón BOOT)

La orden oficial de inicio y parada la da el juez (el profesor) con su **mando de infrarrojos RC5** al módulo ST4RT.
Para practicar sin mando:

- Pulsa **BOOT** en la DevKit (con el robot ya encendido, no mientras pulsas RST) o envía **`s`** por el Monitor Serie:
  cuenta atrás de **5 s** y empieza a combatir.
- Vuelve a pulsar **BOOT** o envía **`p`**: frena y se queda esperando otra vez.
- El ST4RT funciona a la vez. Si el módulo da la orden de parada, manda él.
- **Para la competición**, pon `ARRANQUE_PRACTICA = false` en `sumo_lhdt_v2.ino` y vuelve a subirlo.

### Ver qué hace el robot (Monitor Serie)

Con el USB conectado y el Monitor Serie a 115200, el programa de sumo escribe 4 líneas por segundo, por ejemplo:

```
[COMBATE] ST4RT S=0 K=0 | suelo izq 2950/1622 mV negro, der 3300/1815 mV negro | dist izq 0 der 230 mm | RIVAL A LA DER -> motores izq  +45 % der  +14 % STBY=1 | bat 7.92 V | vuelta max 3 ms
```

- Entre corchetes, el estado: ESPERANDO, CUENTA ATRAS, COMBATE o PARADO.
- `suelo`: la lectura y el umbral de cada sensor. Si sale BLANCO sin estar en la línea, el robot creerá que está en el borde y solo irá marcha atrás.
  Si un sensor está roto, pon `USAR_SUELO_IZQ` o `USAR_SUELO_DER` a `false`.
- `dist`: lo que ven los VL53L0X (0 = nada). FALLO = ese sensor no arrancó.
- Lo que decide hacer y lo que manda a los motores (en %), y si los drivers están activados (STBY=1).

Qué hace el robot en combate:

- **Línea blanca** (prioridad máxima): freno corto, marcha atrás 0,2 s y giro hacia dentro.
- **Rival visto por los dos sensores**: a por él al 85 %.
- **Rival visto por uno**: gira hacia ese lado.
- **Nada**: gira sobre sí mismo buscando.

Protecciones:

- **Calentamiento del TB6612**: si lleva **2 s seguidos empujando** por encima del 70 %, la potencia baja al
  **70 %** hasta que afloje medio segundo. Con los motores casi bloqueados, el driver se calienta si se le
  pide el máximo mucho rato.
- **Freno de 30 ms antes de invertir el giro**, para no pedir el doble de corriente de golpe.

Valores para ajustar en pruebas (están arriba del todo en `sumo_lhdt_v2.ino`, marcados "A AJUSTAR"):
`POT_ATAQUE`, `POT_GIRO`, `POT_BUSQUEDA`, `T_ATRAS_MS`, `T_GIRO_MS`, `FACTOR_BLANCO`, `UMBRAL_FIJO_MV`.

### Nota sobre el LED RGB de la DevKit

En muchas DevKitC-1 N16R8 el LED RGB está en el GPIO48, que esta placa usa para el motor derecho (`MD_IN2`).
Es normal que el LED parpadee o cambie de color cuando se mueve ese motor. No afecta.

## Si cambias un pin

Los pines están en `pines.h`. Hay una copia en cada carpeta (Arduino IDE solo ve los archivos de la carpeta
del programa). Si cambias uno, cambia los dos y también `hardware/pcb/scripts/design.py`.

## Conducir el robot por WiFi (`control_wifi_v2`)

1. Sube `control_wifi_v2` (con la batería conectada para que se muevan los motores).
2. En el PC o el móvil, conéctate a la red WiFi **LHDT-robot** (clave **tabernas123**).
3. Abre **http://192.168.4.1** en el navegador.
4. Conduce con las **flechas** o **W A S D** (se pueden combinar, p. ej. W+D gira a la derecha avanzando) o con los botones.
   La barra elige la velocidad (100 % = tope del 85 %). Espacio para parar. La página muestra la batería.
5. Si sueltas la tecla o se corta el WiFi, el robot se para solo en 0,3 s.

Funciona **sin cable**: después de subirlo, desenchufa el USB y deja solo la batería.
La página muestra en directo la batería, los sensores de suelo (mV), las distancias de los VL53L0X,
el módulo ST4RT (S y K) y lo que se manda a cada motor. Los sensores no mueven el robot: solo se muestran.
Para volver a combatir, sube otra vez `sumo_lhdt_v2`.
