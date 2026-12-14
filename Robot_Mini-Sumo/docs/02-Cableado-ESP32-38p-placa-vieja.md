# ESP32 de 38 pines en la placa v2 vieja (con cables, sin placa nueva)

LHDT · Los Hombres de las Tabernas · 14/12/2026. Solución de urgencia: **20 cables Dupont macho-hembra**.
La **hembra** va al pin de la ESP32 nueva y el **macho** al agujero del zócalo viejo (las tiras hembra 1×22 de la placa).

El firmware es el de siempre con el `pines.h` nuevo (ESP32 Dev Module). Ya está en `firmware-v2/` y en el PR 13: **no hay que tocar nada más**.

## Cómo leer el zócalo viejo

Al lado de cada agujero usado, la placa tiene serigrafiado su nombre de la ESP32-S3 (IO4, IO11, 5V…).
Contad los agujeros **desde delante** (el lado de los sensores) = 1. Fila izquierda = la del lado del driver izquierdo.

## Fila izquierda del zócalo viejo

| Agujero (desde delante) | Serigrafía en la placa | Cable desde la ESP32 nueva | Señal |
|---|---|---|---|
| 1 | 3V3 | **3V3** | 3,3 V para sensores y drivers |
| 4 | IO4 | **SP** | Sensor de suelo izquierdo |
| 5 | IO5 | **G32** | XSHUT distancia izquierda |
| 10 | IO17 | **G35** | ST4RT START (S) |
| 11 | IO18 | **G4** | ST4RT KILL (K) |
| 16 | IO10 | **G34** | Batería |
| 17 | IO11 | **G25** | Motor izq PWM |
| 18 | IO12 | **G26** | Motor izq IN1 |
| 19 | IO13 | **G27** | Motor izq IN2 |
| 20 | IO14 | **G33** | STBY de los drivers |
| 21 | 5V | **V5** | 5 V del regulador (por el diodo) |
| 22 | GND | **GND** (el de la fila izquierda) | Masa |

## Fila derecha del zócalo viejo

| Agujero (desde delante) | Serigrafía en la placa | Cable desde la ESP32 nueva | Señal |
|---|---|---|---|
| 1 | GND | **GND** (uno de la fila derecha) | Masa |
| 4 | IO1 | **SN** | Sensor de suelo derecho |
| 5 | IO2 | **G23** | XSHUT distancia derecha |
| 8 | IO40 | **G22** | I2C SCL |
| 9 | IO39 | **G21** | I2C SDA |
| 16 | IO48 | **G17** | Motor der IN2 |
| 17 | IO47 | **G19** | Motor der PWM |
| 18 | IO21 | **G18** | Motor der IN1 |

Los demás agujeros del zócalo viejo se quedan **vacíos**.

## Consejos

- Fijad la ESP32 nueva boca arriba (para leer los nombres) con cinta de doble cara sobre algo aislante (cartón, foam), con los pines al aire para pinchar las hembras. Bridas para que no se suelten los cables con los golpes.
- Antes de nada, **sin batería**, medid con el polímetro que no hay corto entre 3V3–GND, 5V–GND y VBAT–GND en la placa vieja (la ESP32 anterior murió en corto). Y que el cable rojo de la batería va al "+" de la XT30.
- Primera prueba: solo USB, sin batería, programa `prueba_hardware_v2` y Monitor Serie a 115200. Después la batería con las ruedas en el aire.
- Revisad cada cable dos veces: un cable de 5 V (V5) en un pin que no toca puede romper la ESP32 nueva. **V5 solo al agujero 21 (5V) de la fila izquierda; 3V3 solo al agujero 1.**

![Dibujo del cableado](img/cableado_ESP32_38p_placa_vieja.png)
