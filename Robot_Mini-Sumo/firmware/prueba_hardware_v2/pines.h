// pines.h — ESP32 DevKit de 38 pines (ESP32-WROOM-32) sobre la placa v2.1 (LHDT · Los Hombres de las Tabernas)
// Fuente única: hardware/pcb/scripts/design.py (diccionario GPIO). Si cambia allí, cambia aquí.
// En la DevKit: SP = GPIO36, SN = GPIO39, G34 = GPIO34, etc. (los números de abajo son los GPIO).
#pragma once

namespace pin {
// Motor izquierdo (módulo TB6612FNG U3, canales A y B en paralelo)
constexpr int MI_PWM = 25, MI_IN1 = 26, MI_IN2 = 27;
// Motor derecho (módulo TB6612FNG U4, canales A y B en paralelo)
constexpr int MD_PWM = 19, MD_IN1 = 18, MD_IN2 = 17;
// STBY de los dos módulos: 0 = motores apagados (R3 lo deja a 0 mientras arranca la ESP32)
constexpr int MOT_STBY = 33;
// Sensores de suelo QRE1113 analógicos (ADC1; SP = GPIO36, SN = GPIO39, solo entrada)
constexpr int LINEA_IZQ = 36, LINEA_DER = 39;
// Sensores de distancia VL53L0X (I2C, pines por defecto del ESP32) y su pin XSHUT
constexpr int I2C_SDA = 21, I2C_SCL = 22;
constexpr int XSHUT_IZQ = 32, XSHUT_DER = 23;
// Módulo de arranque ST4RT: S (START) y K (KILL), con pull-down de 100 k en la placa
constexpr int ST_START = 35, ST_KILL = 4;
// Batería: divisor 100 k / 33 k (ADC1, GPIO34 solo entrada)
constexpr int VBAT_SENSE = 34;
}  // namespace pin
