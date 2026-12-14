// sumo_lhdt_v2.ino — firmware básico del robot mini-sumo v2 (LHDT · Los Hombres de las Tabernas)
//
// Placa: ESP32-S3-DevKitC-1 + 2 × TB6612FNG + 2 × VL53L0X + 2 × QRE1113 + módulo de arranque ST4RT.
// Compilar con Arduino IDE (o arduino-cli), paquete de placas "esp32" de Espressif (3.x o 4.x)
// La librería "VL53L0X" de Pololu va incluida en esta carpeta. Placa en el IDE: "ESP32S3 Dev Module", "USB CDC On Boot: Enabled".
// Compilado sin errores ni avisos con arduino-cli y el core esp32 4.0.0 (13/12/2026).
// Antes de cargar este programa, pasa la prueba de hardware: firmware/prueba_hardware_v2/.
//
// Estrategia sencilla:
//   1. Espera la orden de inicio del módulo de arranque (pin S a 1).
//   2. Si un sensor de suelo ve blanco: marcha atrás y giro hacia dentro.
//   3. Si los dos sensores de distancia ven al rival: a por él a fondo.
//      Si solo lo ve uno: gira hacia ese lado.
//   4. Si no ve nada: gira sobre sí mismo buscando.
//   5. Con la orden de parada (S a 0 o K a 0): frena y apaga los motores hasta reiniciar.
//
// ⚠️ Los valores marcados "A AJUSTAR" son hipótesis: no se ha probado en un robot real.
#include <Wire.h>
#include "VL53L0X.h"  // librería de Pololu incluida en esta carpeta (no hace falta instalarla)

#include "arranque.h"
#include "pines.h"

// ------------------------------------------------------------------ ajustes
const uint32_t PWM_HZ = 20000;        // fuera del rango audible
const uint8_t PWM_BITS = 10;          // 0..1023
const int PWM_MAX = (1 << PWM_BITS) - 1;
// Signo de cada motor (1 o -1). Copia aquí los valores que te dé la prueba de hardware
// (comando 'a': las dos ruedas tienen que ir hacia delante).
const int SIGNO_IZQ = -1, SIGNO_DER = 1;
// Los motores son de 6 V y la batería da hasta 8,4 V: se limita la potencia para no pasarse.
const float POT_ATAQUE = 0.85f;       // A AJUSTAR
const float POT_GIRO = 0.45f;         // A AJUSTAR
const float POT_BUSQUEDA = 0.40f;     // A AJUSTAR
const uint16_t TOF_MAX_MM = 600;      // más lejos es fuera del dohyo (77 cm de diámetro)
const uint32_t T_ATRAS_MS = 200;      // A AJUSTAR
const uint32_t T_GIRO_MS = 250;       // A AJUSTAR
const uint32_t T_FRENO_MS = 300;
const uint32_t T_FRENO_INV_MS = 30;   // freno corto antes de invertir el giro (evita el pico de corriente)
// Protección térmica del TB6612: empujando a fondo mucho rato (motores casi bloqueados) el driver se
// calienta. Tras T_LIMITE_MS seguidos por encima de POT_LIMITE, la potencia se queda en POT_LIMITE
// hasta que el robot afloje (deje de pedir más de POT_LIMITE durante T_ENFRIAR_MS).
const float POT_LIMITE = 0.70f;
const uint32_t T_LIMITE_MS = 2000;
const uint32_t T_ENFRIAR_MS = 500;
const float FACTOR_BLANCO = 0.55f;    // umbral = 0,55 × lectura sobre negro al arrancar. A AJUSTAR
const uint16_t NEGRO_MIN_MV = 1000;   // si "negro" lee menos, la calibración no vale y se usa UMBRAL_FIJO_MV
const uint16_t UMBRAL_FIJO_MV = 1500; // A AJUSTAR con los valores que muestre la prueba de hardware
const float DIVISOR_VBAT = 133.0f / 33.0f;

// ARRANQUE DE PRÁCTICA (sin mando): botón BOOT de la DevKit o 's' por el Monitor Serie.
//   Pulsar BOOT (o enviar 's'): cuenta atrás de 5 s y a combatir.
//   Volver a pulsar BOOT (o enviar 'p'): frena y vuelve a esperar (se puede empezar otra vez).
// El módulo ST4RT sigue funcionando igual. En la COMPETICIÓN pon esto a false.
const bool ARRANQUE_PRACTICA = true;
const int PIN_BOOT = 0;                // botón BOOT de la DevKit (pulsado = 0)
const uint32_t T_CUENTA_ATRAS_MS = 5000;

// DEPURACIÓN: escribe en el Monitor Serie (115200) qué ve y qué hace el robot cada DEPURAR_MS.
// En la competición se puede dejar (no molesta) o poner a false.
const bool DEPURAR = true;
const uint32_t DEPURAR_MS = 250;
// Si un sensor de suelo está roto o mal conectado, ponlo a false y el robot no lo usará.
const bool USAR_SUELO_IZQ = true, USAR_SUELO_DER = true;

VL53L0X tof_izq, tof_der;
bool tof_ok_izq = false, tof_ok_der = false;
// Lo que se enseña al depurar
const char *dbg_accion = "-";
float dbg_izq = 0, dbg_der = 0;
uint16_t dbg_di = 0, dbg_dd = 0;
Arranque arranque(2);
uint16_t umbral_izq_mv = UMBRAL_FIJO_MV, umbral_der_mv = UMBRAL_FIJO_MV;

// ------------------------------------------------------------------ motores
void motor(int pin_pwm, int pin_in1, int pin_in2, float v) {
  v = constrain(v, -1.0f, 1.0f);
  digitalWrite(pin_in1, v > 0 ? HIGH : LOW);
  digitalWrite(pin_in2, v < 0 ? HIGH : LOW);
  ledcWrite(pin_pwm, (uint32_t)(fabsf(v) * PWM_MAX));
}

void frenar() {  // TB6612: IN1 = IN2 = 1 con PWM a 1 -> cortocircuito del motor = freno
  digitalWrite(pin::MI_IN1, HIGH); digitalWrite(pin::MI_IN2, HIGH);
  digitalWrite(pin::MD_IN1, HIGH); digitalWrite(pin::MD_IN2, HIGH);
  ledcWrite(pin::MI_PWM, PWM_MAX);
  ledcWrite(pin::MD_PWM, PWM_MAX);
}

// Limitador térmico (ver POT_LIMITE). Devuelve el factor máximo permitido ahora mismo.
float limite_termico(float pedido, uint32_t ahora) {
  static uint32_t t_alto = 0, t_bajo = 0;
  static bool limitado = false;
  if (pedido > POT_LIMITE) {
    t_bajo = 0;
    if (!t_alto) t_alto = ahora ? ahora : 1;
    if (ahora - t_alto >= T_LIMITE_MS) limitado = true;
  } else {
    t_alto = 0;
    if (!t_bajo) t_bajo = ahora ? ahora : 1;
    if (limitado && ahora - t_bajo >= T_ENFRIAR_MS) limitado = false;
  }
  return limitado ? POT_LIMITE : 1.0f;
}

void mover(float izq, float der) {
  static int sentido_izq = 0, sentido_der = 0;
  static uint32_t t_inv = 0;
  uint32_t ahora = millis();
  // Freno corto si alguna rueda cambia de sentido: invertir de golpe casi duplica la corriente.
  int si = (izq > 0) - (izq < 0), sd = (der > 0) - (der < 0);
  if ((si && sentido_izq && si != sentido_izq) || (sd && sentido_der && sd != sentido_der)) t_inv = ahora ? ahora : 1;
  if (si) sentido_izq = si;
  if (sd) sentido_der = sd;
  if (t_inv && ahora - t_inv < T_FRENO_INV_MS) { frenar(); dbg_izq = dbg_der = 0; return; }
  t_inv = 0;

  float lim = limite_termico(max(fabsf(izq), fabsf(der)), ahora);
  izq = constrain(izq, -lim, lim);
  der = constrain(der, -lim, lim);
  dbg_izq = izq;
  dbg_der = der;
  motor(pin::MI_PWM, pin::MI_IN1, pin::MI_IN2, SIGNO_IZQ * izq);
  motor(pin::MD_PWM, pin::MD_IN1, pin::MD_IN2, SIGNO_DER * der);
}

// ------------------------------------------------------------------ sensores
uint16_t leer_mv(int pin) { return analogReadMilliVolts(pin); }

// QRE1113: el blanco refleja más luz -> tensión MÁS BAJA que sobre negro
bool blanco_izq() { return USAR_SUELO_IZQ && leer_mv(pin::LINEA_IZQ) < umbral_izq_mv; }
bool blanco_der() { return USAR_SUELO_DER && leer_mv(pin::LINEA_DER) < umbral_der_mv; }

float vbat() { return leer_mv(pin::VBAT_SENSE) * DIVISOR_VBAT / 1000.0f; }

bool iniciar_tof(VL53L0X &s, int xshut, uint8_t direccion) {
  digitalWrite(xshut, HIGH);
  delay(10);
  s.setTimeout(50);
  if (!s.init()) return false;
  s.setAddress(direccion);  // los dos salen de fábrica con 0x29: se cambia uno
  s.setMeasurementTimingBudget(20000);
  s.startContinuous();
  return true;
}

// Lectura SIN ESPERA: si el sensor aún no tiene medida nueva, devuelve la anterior.
// (readRangeContinuousMillimeters() espera hasta 20 ms por sensor y retrasaría ver la línea blanca.)
uint16_t distancia(VL53L0X &s, uint16_t &ultima, uint32_t &t_ultima) {
  uint32_t ahora = millis();
  if (s.readReg(VL53L0X::RESULT_INTERRUPT_STATUS) & 0x07) {
    uint16_t d = s.readReg16Bit(VL53L0X::RESULT_RANGE_STATUS + 10);
    s.writeReg(VL53L0X::SYSTEM_INTERRUPT_CLEAR, 0x01);
    ultima = (d > TOF_MAX_MM) ? 0 : d;  // 0 = no ve nada
    t_ultima = ahora;
  } else if (ahora - t_ultima > 100) {
    ultima = 0;  // el sensor no da medidas (desconectado o colgado): se toma como "no ve nada"
  }
  return ultima;
}

// Se llama al recibir la orden de inicio: en ese momento el robot está seguro sobre el negro del dohyo.
// Tarda ~1 ms. Si la lectura no parece "negro" (sensor suelto, robot fuera), usa el umbral fijo.
void calibrar_suelo() {
  uint32_t si = 0, sd = 0;
  for (int i = 0; i < 16; i++) { si += leer_mv(pin::LINEA_IZQ); sd += leer_mv(pin::LINEA_DER); }
  si /= 16; sd /= 16;
  umbral_izq_mv = si >= NEGRO_MIN_MV ? FACTOR_BLANCO * si : UMBRAL_FIJO_MV;
  umbral_der_mv = sd >= NEGRO_MIN_MV ? FACTOR_BLANCO * sd : UMBRAL_FIJO_MV;
}

// ------------------------------------------------------------------ arranque
void setup() {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
  Serial.setTxTimeoutMs(0);  // sin cable USB, escribir en Serial no debe frenar el programa
#endif
  pinMode(pin::MOT_STBY, OUTPUT);
  digitalWrite(pin::MOT_STBY, LOW);
  const int salidas[] = {pin::MI_IN1, pin::MI_IN2, pin::MD_IN1, pin::MD_IN2};
  for (int p : salidas) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  ledcAttach(pin::MI_PWM, PWM_HZ, PWM_BITS);
  ledcAttach(pin::MD_PWM, PWM_HZ, PWM_BITS);
  pinMode(pin::ST_START, INPUT);
  pinMode(pin::ST_KILL, INPUT);
  pinMode(PIN_BOOT, INPUT_PULLUP);
  analogSetAttenuation(ADC_11db);

  pinMode(pin::XSHUT_IZQ, OUTPUT); digitalWrite(pin::XSHUT_IZQ, LOW);
  pinMode(pin::XSHUT_DER, OUTPUT); digitalWrite(pin::XSHUT_DER, LOW);
  Wire.begin(pin::I2C_SDA, pin::I2C_SCL, 400000);
  delay(10);
  tof_ok_izq = iniciar_tof(tof_izq, pin::XSHUT_IZQ, 0x30);
  tof_ok_der = iniciar_tof(tof_der, pin::XSHUT_DER, 0x31);
  Serial.printf("ToF izq %s, der %s\n", tof_ok_izq ? "OK" : "FALLO", tof_ok_der ? "OK" : "FALLO");

  Serial.printf("Bateria %.2f V. Esperando la orden de inicio del modulo ST4RT...\n", vbat());
  if (ARRANQUE_PRACTICA) Serial.println("Modo practica: pulsa BOOT o envia 's' para empezar (5 s), BOOT o 'p' para parar.");
}

// ------------------------------------------------------------------ arranque de práctica
enum class Practica { ESPERA, CUENTA, COMBATE };
Practica practica = Practica::ESPERA;
uint32_t t_practica = 0;

// Devuelve 's' o 'p' si se ha pedido arrancar o parar (botón BOOT o Monitor Serie), o 0.
char orden_practica(uint32_t ahora) {
  char orden = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 's' || c == 'S') orden = 's';
    if (c == 'p' || c == 'P') orden = 'p';
  }
  static bool antes = false;
  static uint32_t t_boton = 0;
  bool pulsado = digitalRead(PIN_BOOT) == LOW;
  if (pulsado && !antes && ahora - t_boton > 300) {  // antirrebote
    t_boton = ahora;
    orden = (practica == Practica::ESPERA) ? 's' : 'p';
  }
  antes = pulsado;
  return orden;
}

void actualizar_practica(uint32_t ahora) {
  if (!ARRANQUE_PRACTICA) return;
  char orden = orden_practica(ahora);
  if (orden == 's' && practica == Practica::ESPERA) {
    practica = Practica::CUENTA;
    t_practica = ahora;
    Serial.println("PRACTICA: cuenta atras de 5 s...");
  } else if (orden == 'p' && practica != Practica::ESPERA) {
    practica = Practica::ESPERA;
    Serial.println("PRACTICA: parado. Pulsa BOOT o envia 's' para empezar otra vez.");
  }
  if (practica == Practica::CUENTA) {
    static uint32_t seg_antes = 99;
    uint32_t seg = (T_CUENTA_ATRAS_MS - min(ahora - t_practica, T_CUENTA_ATRAS_MS) + 999) / 1000;
    if (seg != seg_antes && seg > 0) { Serial.printf("PRACTICA: %lu...\n", (unsigned long)seg); }
    seg_antes = seg;
  }
  if (practica == Practica::CUENTA && ahora - t_practica >= T_CUENTA_ATRAS_MS) {
    practica = Practica::COMBATE;
    calibrar_suelo();
    Serial.printf("PRACTICA: COMBATE. Umbral suelo izq %u mV, der %u mV\n", umbral_izq_mv, umbral_der_mv);
  }
}

// ------------------------------------------------------------------ bucle
enum class Maniobra { NINGUNA, ATRAS, GIRO };
Maniobra maniobra = Maniobra::NINGUNA;
uint32_t t_maniobra = 0;
int giro_signo = 1;  // 1 = girar a la derecha

// Una línea con todo lo que importa. Ejemplo:
// [COMBATE] ST4RT S=0 K=0 | suelo izq 2950/1622 mV negro, der 3300/1815 mV negro | dist izq 0 der 230 mm |
//   BUSQUEDA -> motores izq +40 % der -40 % STBY=1 | bat 7.92 V | vuelta max 3 ms
void depurar(uint32_t ahora, const char *estado) {
  static uint32_t t = 0, t_vuelta = 0, vuelta_max = 0;
  uint32_t v = ahora - t_vuelta;
  t_vuelta = ahora;
  if (v > vuelta_max) vuelta_max = v;
  if (!DEPURAR || ahora - t < DEPURAR_MS) return;
  t = ahora;
  uint16_t li = leer_mv(pin::LINEA_IZQ), ld = leer_mv(pin::LINEA_DER);
  Serial.printf("[%s] ST4RT S=%d K=%d | suelo izq %4u/%4u mV %s%s, der %4u/%4u mV %s%s | dist izq %s%u der %s%u mm | "
                "%s -> motores izq %+4.0f %% der %+4.0f %% STBY=%d | bat %.2f V | vuelta max %lu ms\n",
                estado, digitalRead(pin::ST_START), digitalRead(pin::ST_KILL),
                li, umbral_izq_mv, li < umbral_izq_mv ? "BLANCO" : "negro", USAR_SUELO_IZQ ? "" : "(no se usa)",
                ld, umbral_der_mv, ld < umbral_der_mv ? "BLANCO" : "negro", USAR_SUELO_DER ? "" : "(no se usa)",
                tof_ok_izq ? "" : "FALLO ", dbg_di, tof_ok_der ? "" : "FALLO ", dbg_dd,
                dbg_accion, dbg_izq * 100, dbg_der * 100, digitalRead(pin::MOT_STBY), vbat(),
                (unsigned long)vuelta_max);
  vuelta_max = 0;
}

void loop() {
  uint32_t ahora = millis();
  // El módulo: S = 1 combate. K = 0 parar ya (si K no está conectado, el pull-down lo deja a 0;
  // por eso K solo se tiene en cuenta una vez empezado el combate).
  bool start = digitalRead(pin::ST_START);
  if (arranque.actualizar(start, ahora) && arranque.estado() == EstadoArranque::COMBATE) {
    calibrar_suelo();
    Serial.printf("COMBATE. Umbral suelo izq %u mV, der %u mV\n", umbral_izq_mv, umbral_der_mv);
  }
  EstadoArranque e = arranque.estado();
  if (e == EstadoArranque::COMBATE && !digitalRead(pin::ST_KILL) && ahora - arranque.t_cambio_ms() > 50) {
    // KILL a 0 en pleno combate: se trata como parada (sin confirmar si el ST4RT usa K así)
    e = EstadoArranque::PARADO;
  }

  // Práctica: solo mientras el módulo no haya dado ninguna orden. La parada del módulo manda siempre.
  actualizar_practica(ahora);
  bool combate = (e == EstadoArranque::COMBATE) ||
                 (ARRANQUE_PRACTICA && e == EstadoArranque::ESPERA && practica == Practica::COMBATE);

  const char *estado = combate ? "COMBATE"
                      : e == EstadoArranque::PARADO ? "PARADO (ST4RT)"
                      : practica == Practica::CUENTA ? "CUENTA ATRAS"
                      : "ESPERANDO: pulsa BOOT o envia s";
  depurar(ahora, estado);

  static bool combate_antes = false;
  static uint32_t t_parada = 0;
  if (combate_antes && !combate) t_parada = ahora ? ahora : 1;  // acaba de parar: frenar un rato
  combate_antes = combate;
  if (!combate) {
    if (t_parada && ahora - t_parada < T_FRENO_MS) {
      digitalWrite(pin::MOT_STBY, HIGH); frenar(); dbg_accion = "FRENO"; dbg_izq = dbg_der = 0; return;
    }
    dbg_accion = "QUIETO";
    mover(0, 0);
    digitalWrite(pin::MOT_STBY, LOW);
    maniobra = Maniobra::NINGUNA;
    return;
  }
  digitalWrite(pin::MOT_STBY, HIGH);

  // 1. Borde: tiene prioridad sobre todo
  bool bi = blanco_izq(), bd = blanco_der();
  if (bi || bd) {
    maniobra = Maniobra::ATRAS;
    t_maniobra = ahora;
    giro_signo = bi ? 1 : -1;  // blanco a la izquierda -> girar a la derecha
  }
  if (maniobra == Maniobra::ATRAS) {
    if (ahora - t_maniobra < T_ATRAS_MS) { dbg_accion = "BORDE: ATRAS"; mover(-POT_ATAQUE, -POT_ATAQUE); return; }
    maniobra = Maniobra::GIRO;
    t_maniobra = ahora;
  }
  if (maniobra == Maniobra::GIRO) {
    if (ahora - t_maniobra < T_GIRO_MS) {
      dbg_accion = "BORDE: GIRO"; mover(giro_signo * POT_GIRO, -giro_signo * POT_GIRO); return;
    }
    maniobra = Maniobra::NINGUNA;
  }

  // 2. Rival
  static uint16_t ult_i = 0, ult_d = 0;
  static uint32_t t_i = 0, t_d = 0;
  uint16_t di = distancia(tof_izq, ult_i, t_i), dd = distancia(tof_der, ult_d, t_d);
  dbg_di = di; dbg_dd = dd;
  if (di && dd) {
    dbg_accion = "ATAQUE";
    mover(POT_ATAQUE, POT_ATAQUE);
  } else if (di) {
    dbg_accion = "RIVAL A LA IZQ";
    mover(POT_GIRO * 0.3f, POT_GIRO);  // está a la izquierda
  } else if (dd) {
    dbg_accion = "RIVAL A LA DER";
    mover(POT_GIRO, POT_GIRO * 0.3f);  // está a la derecha
  } else {
    // 3. Búsqueda: girar sobre sí mismo
    dbg_accion = "BUSQUEDA";
    mover(POT_BUSQUEDA, -POT_BUSQUEDA);
  }
}
