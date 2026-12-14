// prueba_hardware_v2.ino — prueba de la placa v2 ANTES de cargar el programa de sumo (LHDT)
//
// ⚠️ Pon el robot LEVANTADO, con las ruedas en el aire (sobre un bote o una caja).
//
// Qué hace:
//   - Al arrancar: busca dispositivos I2C y pone en marcha los dos VL53L0X (0x30 izq, 0x31 der).
//   - Cada 0,3 s escribe en el Monitor Serie: batería, sensores de suelo, distancias y módulo ST4RT.
//   - Los motores SOLO se mueven cuando tú lo pides escribiendo una letra en el Monitor Serie
//     (115200 baudios) y pulsando Enter. Cada movimiento dura 1 segundo al 40 %.
//
//   1 = rueda izquierda hacia delante     2 = rueda izquierda hacia atrás
//   3 = rueda derecha hacia delante       4 = rueda derecha hacia atrás
//   a = las dos hacia delante (comprobar que el robot "avanzaría")
//   p = pausa / reanuda la impresión de datos
//
// Si con '1' o '3' la rueda gira hacia atrás, cambia el signo de ese motor (1 <-> -1) AQUÍ y en
// SIGNO_IZQ / SIGNO_DER de sumo_lhdt_v2.ino. Repite con 'a' hasta que las dos vayan hacia delante.
#include <Wire.h>
#include "VL53L0X.h"  // librería de Pololu incluida en esta carpeta (no hace falta instalarla)
#include "pines.h"

const int SIGNO_IZQ = -1, SIGNO_DER = 1;  // los mismos que en sumo_lhdt_v2.ino
const float POT_PRUEBA = 0.40f;
const uint32_t PWM_HZ = 20000;
const uint8_t PWM_BITS = 10;
const int PWM_MAX = (1 << PWM_BITS) - 1;
const float DIVISOR_VBAT = 133.0f / 33.0f;

VL53L0X tof_izq, tof_der;
bool ok_izq = false, ok_der = false, imprimir = true;

void motor(int pin_pwm, int pin_in1, int pin_in2, float v) {
  digitalWrite(pin_in1, v > 0 ? HIGH : LOW);
  digitalWrite(pin_in2, v < 0 ? HIGH : LOW);
  ledcWrite(pin_pwm, (uint32_t)(fabsf(v) * PWM_MAX));
}

void mover(float izq, float der, uint32_t ms) {
  Serial.printf(">> Motores: izq %+.0f %%, der %+.0f %% durante %lu ms\n", izq * 100, der * 100, (unsigned long)ms);
  digitalWrite(pin::MOT_STBY, HIGH);
  motor(pin::MI_PWM, pin::MI_IN1, pin::MI_IN2, SIGNO_IZQ * izq);
  motor(pin::MD_PWM, pin::MD_IN1, pin::MD_IN2, SIGNO_DER * der);
  delay(ms);
  motor(pin::MI_PWM, pin::MI_IN1, pin::MI_IN2, 0);
  motor(pin::MD_PWM, pin::MD_IN1, pin::MD_IN2, 0);
  digitalWrite(pin::MOT_STBY, LOW);
  Serial.println(">> Motores parados");
}

bool iniciar_tof(VL53L0X &s, int xshut, uint8_t direccion) {
  digitalWrite(xshut, HIGH);
  delay(10);
  s.setTimeout(100);
  if (!s.init()) return false;
  s.setAddress(direccion);
  s.setMeasurementTimingBudget(20000);
  s.startContinuous();
  return true;
}

void escanear_i2c() {
  Serial.print("Dispositivos I2C encontrados:");
  int n = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) { Serial.printf(" 0x%02X", a); n++; }
  }
  Serial.println(n ? "" : " NINGUNO (revisa cables SDA/SCL, 3V3 y GND de los VL53L0X)");
}

void setup() {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
  Serial.setTxTimeoutMs(0);  // sin cable USB, escribir en Serial no debe frenar el programa
#endif
  // Espera hasta 5 s a que el Monitor Serie esté abierto (por el USB nativo). Si no lo está, sigue igual.
  while (!Serial && millis() < 5000) delay(10);
  delay(500);
  for (int i = 0; i < 3; i++) Serial.println("=== Prueba de hardware robot v2 LHDT: la ESP32 funciona ===");

  pinMode(pin::MOT_STBY, OUTPUT);
  digitalWrite(pin::MOT_STBY, LOW);
  const int salidas[] = {pin::MI_IN1, pin::MI_IN2, pin::MD_IN1, pin::MD_IN2};
  for (int p : salidas) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  bool pwm_i = ledcAttach(pin::MI_PWM, PWM_HZ, PWM_BITS);
  bool pwm_d = ledcAttach(pin::MD_PWM, PWM_HZ, PWM_BITS);
  Serial.printf("PWM motor izq (GPIO%d): %s   der (GPIO%d): %s\n", pin::MI_PWM, pwm_i ? "OK" : "FALLO",
                pin::MD_PWM, pwm_d ? "OK" : "FALLO");
  Serial.println("Recuerda: los motores solo se mueven con la BATERIA conectada (el USB no les da corriente).");
  pinMode(pin::ST_START, INPUT);
  pinMode(pin::ST_KILL, INPUT);
  analogSetAttenuation(ADC_11db);

  // Los dos VL53L0X apagados con XSHUT; se enciende uno, se le cambia la dirección, luego el otro.
  pinMode(pin::XSHUT_IZQ, OUTPUT); digitalWrite(pin::XSHUT_IZQ, LOW);
  pinMode(pin::XSHUT_DER, OUTPUT); digitalWrite(pin::XSHUT_DER, LOW);
  Serial.println("Iniciando I2C...");
  Wire.begin(pin::I2C_SDA, pin::I2C_SCL, 100000);
  Wire.setTimeOut(20);  // si el bus está mal conectado, no se queda colgado
  delay(10);
  Serial.println("Con los dos XSHUT a 0 no deberia aparecer ninguno:");
  escanear_i2c();
  Serial.println("Iniciando VL53L0X izquierdo...");
  ok_izq = iniciar_tof(tof_izq, pin::XSHUT_IZQ, 0x30);
  Serial.println("Iniciando VL53L0X derecho...");
  ok_der = iniciar_tof(tof_der, pin::XSHUT_DER, 0x31);
  Serial.println("Ahora deberian aparecer 0x30 (izq) y 0x31 (der):");
  escanear_i2c();
  Serial.printf("VL53L0X izquierdo: %s   derecho: %s\n", ok_izq ? "OK" : "FALLO", ok_der ? "OK" : "FALLO");
  Serial.println("Comandos: 1/2 rueda izq adelante/atras, 3/4 rueda der adelante/atras, a = las dos, p = pausa");
}

void loop() {
  if (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case '1': mover(POT_PRUEBA, 0, 1000); break;
      case '2': mover(-POT_PRUEBA, 0, 1000); break;
      case '3': mover(0, POT_PRUEBA, 1000); break;
      case '4': mover(0, -POT_PRUEBA, 1000); break;
      case 'a': case 'A': mover(POT_PRUEBA, POT_PRUEBA, 1000); break;
      case 'p': case 'P': imprimir = !imprimir; break;
      default: break;  // Enter y otros caracteres
    }
  }

  static uint32_t t = 0;
  if (!imprimir || millis() - t < 500) return;
  t = millis();
  float vb = analogReadMilliVolts(pin::VBAT_SENSE) * DIVISOR_VBAT / 1000.0f;
  int li = analogReadMilliVolts(pin::LINEA_IZQ), ld = analogReadMilliVolts(pin::LINEA_DER);
  int di = ok_izq ? tof_izq.readRangeContinuousMillimeters() : -1;
  int dd = ok_der ? tof_der.readRangeContinuousMillimeters() : -1;
  int s = digitalRead(pin::ST_START), k = digitalRead(pin::ST_KILL);
  Serial.printf("Bat %.2f V%s | Suelo izq %4d mV der %4d mV | Dist izq %5d mm der %5d mm | ST4RT S=%d K=%d %s\n",
                vb, vb < 7.0f ? " (BAJA)" : "", li, ld, di, dd, s, k,
                s ? "-> COMBATE" : (k ? "-> listo/esperando" : "-> parado o sin modulo"));
}
