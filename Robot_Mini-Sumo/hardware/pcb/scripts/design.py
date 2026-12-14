"""Circuito de la placa v2 «básica» (fuente única de verdad).

Robot de 2 motores. Todo es de agujero pasante (THT) para soldarlo a mano:
módulos enchufados en tiras de pines (ESP32 DevKit de 38 pines y dos TB6612FNG),
resistencias de 1/4 W, condensadores cerámicos de disco y electrolíticos,
regulador en TO-220. Los sensores de suelo (QRE1113) y de distancia (VL53L0X)
son los módulos que ya tiene el equipo, conectados por cable a tiras de pines.

Cada componente: referencia, símbolo, valor, huella, {pin: red}, grupo del esquemático y nota.
gen_sch.py, gen_pcb.py y gen_bom.py leen este fichero.
"""

PROJECT = 'robot_sumo'
TITLE = 'Robot Mini-Sumo LHDT · Placa basica'
COMPANY = 'LHDT · Los Hombres de las Tabernas'
REV = 'v2.1'

# Huellas THT (librerías estándar de KiCad)
R_THT = 'Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P10.16mm_Horizontal'
C_DISCO = 'Capacitor_THT:C_Disc_D5.0mm_W2.5mm_P5.00mm'
CP_8 = 'Capacitor_THT:CP_Radial_D8.0mm_P3.50mm'
CP_6 = 'Capacitor_THT:CP_Radial_D6.3mm_P2.50mm'
TIRA = 'Connector_PinHeader_2.54mm:PinHeader_1x0{n}_P2.54mm_Vertical'

parts = []


def add(ref, lib, value, fp, nets, group, nota='', dnp=False):
    parts.append(dict(ref=ref, lib=lib, value=value, fp=fp, nets=nets, group=group, mpn=nota, dnp=dnp))


def R(ref, value, a, b, group, nota='Resistencia 1/4 W'):
    add(ref, 'Device:R', value, R_THT, {'1': a, '2': b}, group, nota)


def C(ref, value, a, b, group, nota='Condensador cerámico de disco, paso 5 mm'):
    add(ref, 'Device:C', value, C_DISCO, {'1': a, '2': b}, group, nota)


def CP(ref, value, pos, neg, group, fp=CP_8, nota='Electrolítico radial'):
    add(ref, 'Device:C_Polarized', value, fp, {'1': pos, '2': neg}, group, nota)


# ---------------------------------------------------------------- 1. Batería
# LiPo 2S (6,0–8,4 V) con XT30. El robot se enciende al enchufar el XT30.
# El XT30 tiene forma: no se puede enchufar al revés.
G = '1. Bateria'
add('J1', 'Connector_Generic:Conn_01x02', 'BATERIA 2S (XT30)',
    'Connector_AMASS:AMASS_XT30UPB-M_1x02_P5.0mm_Vertical',
    {'1': 'GND', '2': 'VBAT_RAW'}, G, 'AMASS XT30UPB-M macho, vertical, de agujero pasante')
# Fusible de cuchilla mini: 2 motores bloqueados a 8,4 V ≈ 2 × 2,24 A + electrónica ≈ 4,8 A
add('F1', 'Device:Fuse', '7.5A', 'Fuse:Fuseholder_Blade_Mini_Keystone_3568',
    {'1': 'VBAT_RAW', '2': 'VBAT'}, G, 'Portafusibles Keystone 3568 + fusible de cuchilla mini (ATM) de 7,5 A')
CP('C1', '470u 16V', 'VBAT', 'GND', G, nota='Electrolítico 470 µF 16 V, Ø8 mm, paso 3,5 mm (reserva de los motores)')
# Medida de batería: 8,4 V -> 2,08 V en el ADC
R('R1', '100k', 'VBAT', 'VBAT_SENSE', G)
R('R2', '33k', 'VBAT_SENSE', 'GND', G)
C('C3', '100n', 'VBAT_SENSE', 'GND', G)

# ---------------------------------------------------------------- 2. 5 V para la ESP32
# Regulador lineal de baja caída LM2940CT-5.0 (TO-220, patillas 1 IN, 2 GND, 3 OUT, como un 7805).
# Caída ≤ 0,5 V: da 5 V hasta con la batería a 5,5 V. Pide ≥ 22 µF a la salida (C5).
G = '2. Regulador 5 V'
add('U1', 'Regulator_Linear:L7805', 'LM2940CT-5.0', 'Package_TO_SOT_THT:TO-220-3_Vertical',
    {'1': 'VBAT', '2': 'GND', '3': '+5V'}, G, 'LM2940CT-5.0 (TO-220). Mismo patillaje que un 7805')
C('C4', '470n', 'VBAT', 'GND', G)
CP('C5', '47u 10V', '+5V', 'GND', G, fp=CP_6, nota='Electrolítico 47 µF 10 V, Ø6,3 mm, paso 2,5 mm')
# Diodo: con el USB de la DevKit enchufado, su 5 V no se mete en el regulador
add('D1', 'Diode:1N5819', '1N5819', 'Diode_THT:D_DO-41_SOD81_P10.16mm_Horizontal',
    {'1': 'V5_ESP', '2': '+5V'}, G, 'Diodo Schottky 1N5819 (DO-41)')
# (Sin LED propio: la DevKit ya trae el suyo de alimentación.)

# ---------------------------------------------------------------- 3. ESP32 DevKit de 38 pines
# Placa ESP32 DevKit clásica (ESP32-WROOM-32, CP2102, USB-C) pinchada en dos tiras hembra 1×19 de 2,54 mm
# (filas a 25,4 mm). Sustituye a la ESP32-S3-DevKitC-1 (2×22) desde la revisión v2.1 (14/12/2026).
# Pines del símbolo: 1–19 = fila izquierda (3V3 … V5), 20–38 = fila derecha (GND … CLK), de la antena al USB.
# Reglas del ESP32 clásico seguidas al elegir pines:
#   - GPIO34, 35, 36 (SP) y 39 (SN) solo son entradas: sensores de suelo, batería y START del ST4RT.
#   - Las lecturas analógicas van en el ADC1 (GPIO32–39): el ADC2 no funciona con la WiFi encendida.
#   - No se usan los pines de la flash (GPIO6–11: CLK, SD0–SD3, CMD) ni los de arranque (GPIO0, 2, 5, 12, 15)
#     ni el puerto serie del USB (GPIO1 TXD, GPIO3 RXD).
#   - MOT_STBY en GPIO33, que no da pulsos al arrancar; R3 lo deja a 0 hasta que el programa lo active.
# La DevKit hace los 3,3 V con su propio regulador (AMS1117) y los da por su pin 3V3 para los sensores.
G = '3. ESP32 DevKit 38 pines'
DEVKIT_J1 = {   # pin de la fila izquierda -> red   (GPIO en el comentario)
    1: '+3V3',
    3: 'LINEA_IZQ',             # SP = GPIO36 (ADC1, solo entrada)
    4: 'LINEA_DER',             # SN = GPIO39 (ADC1, solo entrada)
    5: 'VBAT_SENSE',            # GPIO34 (ADC1, solo entrada)
    6: 'ST_START',              # GPIO35 (solo entrada; pull-down R6)
    7: 'XSHUT_IZQ',             # GPIO32
    8: 'MOT_STBY',              # GPIO33: activa los dos drivers
    9: 'MI_PWM', 10: 'MI_IN1', 11: 'MI_IN2',    # GPIO25, 26, 27: motor izquierdo
    14: 'GND',
    19: 'V5_ESP',               # V5: entrada de 5 V de la DevKit (por D1)
}
DEVKIT_J3 = {   # pin de la fila derecha (1 = GND delantero) -> red
    1: 'GND',
    2: 'XSHUT_DER',             # GPIO23
    3: 'I2C_SCL',               # GPIO22 (SCL por defecto del ESP32)
    6: 'I2C_SDA',               # GPIO21 (SDA por defecto del ESP32)
    7: 'GND',
    8: 'MD_PWM', 9: 'MD_IN1',   # GPIO19, GPIO18: motor derecho
    11: 'MD_IN2',               # GPIO17
    13: 'ST_KILL',              # GPIO4 (pull-down R7)
}
GPIO = {  # para el firmware y la documentación
    'LINEA_IZQ': 36, 'LINEA_DER': 39, 'VBAT_SENSE': 34, 'ST_START': 35, 'XSHUT_IZQ': 32, 'MOT_STBY': 33,
    'MI_PWM': 25, 'MI_IN1': 26, 'MI_IN2': 27, 'XSHUT_DER': 23, 'I2C_SCL': 22, 'I2C_SDA': 21,
    'MD_PWM': 19, 'MD_IN1': 18, 'MD_IN2': 17, 'ST_KILL': 4,
}
esp = {str(k): v for k, v in DEVKIT_J1.items()}
esp.update({str(19 + k): v for k, v in DEVKIT_J3.items()})
add('U2', 'Sumo:ESP32_DevKit_38p', 'ESP32 DevKit 38p', 'Sumo:ESP32_DevKit_38p_Zocalo', esp, G,
    'ESP32 DevKit 38 pines (ESP32-WROOM-32, CP2102, USB-C) + 2 tiras hembra 1×19 de 2,54 mm')
R('R3', '100k', 'MOT_STBY', 'GND', G)   # motores parados mientras arranca la ESP32

# ---------------------------------------------------------------- 4 y 5. Drivers de motor
# Módulo TB6612FNG (formato SparkFun ROB-14450: 20,3 × 20,3 mm, dos filas de 8 pines a 15,24 mm).
# Un módulo por motor con sus dos canales EN PARALELO (A y B unidos): 2,4 A continuos y 6,4 A de pico
# por motor, por encima del bloqueo estimado de un N20 a 8,4 V (2,24 A).
# Pines del símbolo = pines del módulo: 1–8 fila de potencia, 9–16 fila de control.
for ref, lado, cref, mref, nom in (('U3', 'MI', 'C6', 'J2', 'IZQUIERDO'), ('U4', 'MD', 'C7', 'J3', 'DERECHO')):
    G = f'{4 if lado == "MI" else 5}. Motor {nom.lower()}'
    add(ref, 'Sumo:TB6612FNG_Modulo', 'TB6612FNG', 'Sumo:TB6612FNG_Modulo' + ('_Girado' if lado == 'MD' else ''), {
        '1': 'GND', '2': f'{lado}_A', '3': f'{lado}_B', '4': f'{lado}_B', '5': f'{lado}_A',   # BO1, BO2, AO2, AO1
        '6': 'GND', '7': '+3V3', '8': 'VBAT',
        '9': f'{lado}_PWM', '10': f'{lado}_IN2', '11': f'{lado}_IN1', '12': 'MOT_STBY',
        '13': f'{lado}_IN1', '14': f'{lado}_IN2', '15': f'{lado}_PWM', '16': 'GND'}, G,
        'Módulo TB6612FNG (SparkFun ROB-14450 o clon con el mismo patillaje) + 2 tiras hembra 1×8')
    CP(cref, '100u 16V', 'VBAT', 'GND', G, fp=CP_6, nota='Electrolítico 100 µF 16 V, Ø6,3 mm, paso 2,5 mm')
    add(mref, 'Connector_Generic:Conn_01x02', f'MOTOR {nom}',
        'TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal',
        {'1': f'{lado}_A', '2': f'{lado}_B'}, G, 'Clema de tornillo 2 polos, paso 5,08 mm')

# ---------------------------------------------------------------- 6. Sensores
G = '6. Sensores'
# Bus I²C de los dos VL53L0X. Misma dirección de fábrica (0x29): XSHUT permite cambiarla al arrancar.
R('R4', '4.7k', '+3V3', 'I2C_SDA', G)
R('R5', '4.7k', '+3V3', 'I2C_SCL', G)
for ref, s, nom in (('J4', 'IZQ', 'DISTANCIA IZQ'), ('J5', 'DER', 'DISTANCIA DER')):
    add(ref, 'Connector_Generic:Conn_01x05', nom, TIRA.format(n=5),
        {'1': '+3V3', '2': 'GND', '3': 'I2C_SCL', '4': 'I2C_SDA', '5': f'XSHUT_{s}'}, G,
        'Tira macho 1×5, 2,54 mm. Cable Dupont al módulo VL53L0X')
for ref, s, nom in (('J6', 'IZQ', 'SUELO IZQ'), ('J7', 'DER', 'SUELO DER')):
    add(ref, 'Connector_Generic:Conn_01x03', nom, TIRA.format(n=3),
        {'1': '+3V3', '2': 'GND', '3': f'LINEA_{s}'}, G,
        'Tira macho 1×3, 2,54 mm. Cable Dupont al módulo QRE1113 analógico')

# ---------------------------------------------------------------- 7. Módulo de arranque (ST4RT)
# Lo entrega el profesor. Pines + (2,8–5,2 V), − , S (START) y K (KILL). Orden físico de los pines
# SIN CONFIRMAR: el cable Dupont se hace a medida. Se alimenta a 3,3 V para que S y K no pasen de 3,3 V.
# Pull-down de 100 k: sin módulo, la ESP32 lee "no arrancar".
G = '7. Modulo de arranque'
add('J8', 'Connector_Generic:Conn_01x04', 'ARRANQUE ST4RT', TIRA.format(n=4),
    {'1': '+3V3', '2': 'GND', '3': 'ST_START', '4': 'ST_KILL'}, G,
    'Tira macho 1×4, 2,54 mm. Cable Dupont a medida hasta el módulo')
R('R6', '100k', 'ST_START', 'GND', G)
R('R7', '100k', 'ST_KILL', 'GND', G)

# ---------------------------------------------------------------- Mecánica
G = '8. Taladros'
for i in range(1, 5):
    add(f'H{i}', 'Mechanical:MountingHole', 'M3', 'MountingHole:MountingHole_3.2mm_M3', {}, G)

# Redes alimentadas por pines pasivos (necesitan PWR_FLAG en el ERC)
POWER_FLAGS = ['GND', 'VBAT', 'V5_ESP']
