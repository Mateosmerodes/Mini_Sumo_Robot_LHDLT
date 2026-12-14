// control_wifi_v2.ino — conducir el robot v2 desde el PC o el móvil por WiFi (LHDT · Los Hombres de las Tabernas)
//
// La ESP32 crea su propia red WiFi. Te conectas a ella y abres http://192.168.4.1 en el navegador.
//   Red: LHDT-robot      Contraseña: tabernas123   (cámbialas abajo si queréis)
// Control: flechas o W A S D del teclado (se pueden combinar, p. ej. W+A), o los botones en pantalla.
//          Barra de velocidad. Espacio = parar.
// Seguridad: si deja de llegar una orden durante 300 ms (sueltas la tecla, se corta el WiFi,
//            cierras la pestaña), el robot se para solo.
// También por el Monitor Serie (115200, cable USB): w a s d + Enter mueven 0,3 s; x para.
//
// No hace falta el cable USB: el robot funciona solo con la batería y manda sus datos a la página
// (batería, sensores de suelo, distancias, módulo ST4RT y lo que manda a cada motor).
// Los sensores no mueven el robot: solo se muestran. Lo conduces tú.
// Los motores necesitan la BATERÍA conectada: con solo el USB no se mueven.
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include "VL53L0X.h"  // librería de Pololu incluida en esta carpeta
#include "pines.h"
#include <esp_system.h>

// Contador de arranques que sobrevive a los reinicios (no al quitar la batería).
// Si sube solo mientras conduces, la ESP32 se está reiniciando (casi siempre por bajón de tensión).
RTC_NOINIT_ATTR uint32_t arranques_marca, arranques;
const char *motivo_reinicio = "?";

const char *texto_reinicio(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "encendido normal";
    case ESP_RST_BROWNOUT: return "BAJON DE TENSION";
    case ESP_RST_SW: return "reinicio por programa";
    case ESP_RST_PANIC: return "fallo del programa";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "programa colgado (watchdog)";
    case ESP_RST_EXT: return "boton RST";
    case ESP_RST_USB: return "USB";
    default: return "otro";
  }
}

const char *RED = "LHDT-robot";
const char *CLAVE = "tabernas123";     // mínimo 8 caracteres
const int SIGNO_IZQ = -1, SIGNO_DER = 1;  // los mismos que en sumo_lhdt_v2.ino
const float POT_MAX = 0.85f;           // tope, igual que el ataque del programa de sumo
const float POT_LIMITE = 0.70f;        // protección térmica del TB6612: tras 2 s por encima, baja a esto
const uint32_t T_LIMITE_MS = 2000, T_ENFRIAR_MS = 500;
const uint32_t T_HOMBRE_MUERTO_MS = 300;
const uint32_t PWM_HZ = 20000;
const uint8_t PWM_BITS = 10;
const int PWM_MAX = (1 << PWM_BITS) - 1;
const float DIVISOR_VBAT = 133.0f / 33.0f;

const uint16_t TOF_MAX_MM = 1200;

WebServer servidor(80);
VL53L0X tof_izq, tof_der;
bool tof_ok_izq = false, tof_ok_der = false;
uint16_t dist_izq = 0, dist_der = 0;
float aplicado_izq = 0, aplicado_der = 0;
bool limitado_termico = false;
uint32_t t_ultima_orden = 0;
float pedido_izq = 0, pedido_der = 0;

// ------------------------------------------------------------------ motores
void motor(int pin_pwm, int pin_in1, int pin_in2, float v) {
  v = constrain(v, -1.0f, 1.0f);
  digitalWrite(pin_in1, v > 0 ? HIGH : LOW);
  digitalWrite(pin_in2, v < 0 ? HIGH : LOW);
  ledcWrite(pin_pwm, (uint32_t)(fabsf(v) * PWM_MAX));
}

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
  limitado_termico = limitado;
  return limitado ? POT_LIMITE : POT_MAX;
}

// Rampa: la potencia sube como mucho RAMPA_POR_MS por milisegundo (de 0 a 85 % en ~70 ms).
// Arrancar los motores de golpe pide un pico de corriente que hace bajar la batería y, con el L7805,
// puede dejar a la ESP32 sin tensión suficiente.
const float RAMPA_POR_MS = 0.012f;

float rampa(float actual, float objetivo, float paso) {
  if (objetivo == 0) return 0;                                        // parar es inmediato
  if (actual != 0 && (objetivo > 0) != (actual > 0)) actual = 0;    // cambio de sentido: rampa desde 0
  if (objetivo > actual) return min(objetivo, actual + paso);
  return max(objetivo, actual - paso);
}

void aplicar(float izq, float der) {
  static uint32_t t_antes = 0;
  uint32_t ahora = millis();
  float paso = (ahora - t_antes) * RAMPA_POR_MS;
  t_antes = ahora;
  float lim = limite_termico(max(fabsf(izq), fabsf(der)), ahora);
  izq = rampa(aplicado_izq, constrain(izq, -lim, lim), paso);
  der = rampa(aplicado_der, constrain(der, -lim, lim), paso);
  aplicado_izq = izq;
  aplicado_der = der;
  digitalWrite(pin::MOT_STBY, (izq != 0 || der != 0) ? HIGH : LOW);
  motor(pin::MI_PWM, pin::MI_IN1, pin::MI_IN2, SIGNO_IZQ * izq);
  motor(pin::MD_PWM, pin::MD_IN1, pin::MD_IN2, SIGNO_DER * der);
}

void ordenar(float izq, float der) {
  pedido_izq = izq;
  pedido_der = der;
  t_ultima_orden = millis();
}

float vbat() { return analogReadMilliVolts(pin::VBAT_SENSE) * DIVISOR_VBAT / 1000.0f; }

// ------------------------------------------------------------------ sensores de distancia
bool iniciar_tof(VL53L0X &s, int xshut, uint8_t direccion) {
  digitalWrite(xshut, HIGH);
  delay(10);
  s.setTimeout(50);
  if (!s.init()) return false;
  s.setAddress(direccion);
  s.setMeasurementTimingBudget(33000);
  s.startContinuous();
  return true;
}

// Lectura sin esperar: si hay medida nueva la guarda (0 = no ve nada).
void leer_tof(VL53L0X &s, bool ok, uint16_t &dist) {
  if (!ok) return;
  if (s.readReg(VL53L0X::RESULT_INTERRUPT_STATUS) & 0x07) {
    uint16_t d = s.readReg16Bit(VL53L0X::RESULT_RANGE_STATUS + 10);
    s.writeReg(VL53L0X::SYSTEM_INTERRUPT_CLEAR, 0x01);
    dist = (d > TOF_MAX_MM) ? 0 : d;
  }
}

// ------------------------------------------------------------------ página web
const char PAGINA[] PROGMEM = R"HTML(<!DOCTYPE html><html lang="es"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,user-scalable=no"><title>LHDT robot</title>
<style>body{font-family:sans-serif;background:#111;color:#eee;text-align:center;margin:0;padding:12px;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none}
h1{font-size:20px;margin:6px}#est{font-size:16px;margin:8px}
.g{display:grid;grid-template-columns:repeat(3,90px);gap:8px;justify-content:center;margin:14px}
button{height:90px;font-size:32px;border:0;border-radius:12px;background:#333;color:#eee;touch-action:none}
button.on{background:#c33}input{width:260px}
table{margin:10px auto;border-collapse:collapse;font-size:16px}td{padding:4px 10px;border-bottom:1px solid #333;text-align:left}
td.v{font-weight:bold;text-align:right;min-width:110px}.mal{color:#f66}.ok{color:#6f6}</style></head><body>
<h1>LHDT · Los Hombres de las Tabernas</h1>
<div id="est">Conectando...</div>
<div class="g"><span></span><button id="w">&#9650;</button><span></span>
<button id="a">&#9664;</button><button id="x">&#9632;</button><button id="d">&#9654;</button>
<span></span><button id="s">&#9660;</button><span></span></div>
<div>Velocidad: <span id="vv">50</span> %<br><input id="vel" type="range" min="10" max="100" value="50"></div>
<table>
<tr><td>Bateria</td><td class="v" id="t_bat">--</td></tr>
<tr><td>Suelo izq / der</td><td class="v" id="t_suelo">--</td></tr>
<tr><td>Distancia izq / der</td><td class="v" id="t_dist">--</td></tr>
<tr><td>Modulo ST4RT</td><td class="v" id="t_st">--</td></tr>
<tr><td>Motores izq / der</td><td class="v" id="t_mot">--</td></tr>
<tr><td>Arranques / ultimo motivo</td><td class="v" id="t_arr">--</td></tr>
</table>
<p>Movil: manten pulsados los botones. PC: flechas o W A S D (combinables), espacio para parar.<br>Si sueltas, el robot se para.</p>
<script>
const k={w:0,a:0,s:0,d:0};const vel=document.getElementById('vel');
vel.oninput=()=>document.getElementById('vv').textContent=vel.value;
const map={ArrowUp:'w',ArrowLeft:'a',ArrowDown:'s',ArrowRight:'d',w:'w',a:'a',s:'s',d:'d',W:'w',A:'a',S:'s',D:'d'};
onkeydown=e=>{if(e.key==' '){for(const c in k)k[c]=0;}else if(map[e.key])k[map[e.key]]=1;e.preventDefault();pinta()};
onkeyup=e=>{if(map[e.key])k[map[e.key]]=0;pinta()};
onblur=()=>{for(const c in k)k[c]=0;pinta()};
for(const c of ['w','a','s','d']){const b=document.getElementById(c);
 b.onpointerdown=e=>{k[c]=1;b.setPointerCapture(e.pointerId);pinta()};
 b.onpointerup=b.onpointercancel=()=>{k[c]=0;pinta()};}
document.getElementById('x').onpointerdown=()=>{for(const c in k)k[c]=0;pinta()};
oncontextmenu=e=>e.preventDefault();
function pinta(){for(const c in k)document.getElementById(c).className=k[c]?'on':''}
function $(i){return document.getElementById(i)}
function dist(ok,d){return ok?(d?d+' mm':'nada'):'<span class="mal">FALLO</span>'}
function pon(t){$('est').innerHTML='<span class="ok">Conectado</span>'+(t.lim?' &middot; <span class="mal">potencia limitada (calor)</span>':'');
 $('t_bat').innerHTML=(t.bat<7?'<span class="mal">':'<span>')+t.bat.toFixed(2)+' V</span>';
 $('t_suelo').textContent=t.li+' / '+t.ld+' mV';
 $('t_dist').innerHTML=dist(t.oi,t.di)+' / '+dist(t.od,t.dd);
 $('t_st').textContent='S='+t.s+' K='+t.k+(t.s?' (COMBATE)':'');
 $('t_arr').innerHTML=t.arr+' / '+(t.mot=='BAJON DE TENSION'?'<span class="mal">'+t.mot+'</span>':t.mot);
 $('t_mot').textContent=Math.round(t.mi*100)+' % / '+Math.round(t.md*100)+' %';}
let ocupado=false;
setInterval(async()=>{if(ocupado)return;const v=vel.value/100;
 let f=k.w-k.s,g=k.d-k.a;let i,d;
 if(f){i=f;d=f;if(g>0)d=f*0.3;if(g<0)i=f*0.3;}else{i=g*0.6;d=-g*0.6;}
 ocupado=true;try{const r=await fetch('/m?i='+(i*v).toFixed(2)+'&d='+(d*v).toFixed(2),{cache:'no-store'});
 const t=await r.json();pon(t);}
 catch(e){$('est').innerHTML='<span class="mal">Sin conexion con el robot</span>';}ocupado=false;},100);
</script></body></html>)HTML";

void web_pagina() { servidor.send_P(200, "text/html", PAGINA); }

void web_mover() {
  float i = servidor.arg("i").toFloat(), d = servidor.arg("d").toFloat();
  ordenar(constrain(i, -1.0f, 1.0f), constrain(d, -1.0f, 1.0f));
  char json[256];
  snprintf(json, sizeof(json),
           "{\"bat\":%.2f,\"li\":%u,\"ld\":%u,\"oi\":%d,\"od\":%d,\"di\":%u,\"dd\":%u,"
           "\"s\":%d,\"k\":%d,\"mi\":%.2f,\"md\":%.2f,\"lim\":%d,\"arr\":%lu,\"mot\":\"%s\"}",
           vbat(), (unsigned)analogReadMilliVolts(pin::LINEA_IZQ), (unsigned)analogReadMilliVolts(pin::LINEA_DER),
           tof_ok_izq, tof_ok_der, dist_izq, dist_der, digitalRead(pin::ST_START), digitalRead(pin::ST_KILL),
           aplicado_izq, aplicado_der, limitado_termico, (unsigned long)arranques, motivo_reinicio);
  servidor.send(200, "application/json", json);
}

// ------------------------------------------------------------------ serie
void leer_serie() {
  while (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case 'w': case 'W': ordenar(0.5f, 0.5f); break;
      case 's': case 'S': ordenar(-0.5f, -0.5f); break;
      case 'a': case 'A': ordenar(-0.4f, 0.4f); break;
      case 'd': case 'D': ordenar(0.4f, -0.4f); break;
      case 'x': case 'X': ordenar(0, 0); break;
      default: break;
    }
  }
}

// ------------------------------------------------------------------ arranque
void setup() {
  Serial.begin(115200);
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
  Serial.setTxTimeoutMs(0);  // sin cable USB, escribir en Serial no debe frenar el programa
#endif
  while (!Serial && millis() < 3000) delay(10);
  Serial.println("=== Control WiFi robot v2 LHDT ===");

  pinMode(pin::MOT_STBY, OUTPUT);
  digitalWrite(pin::MOT_STBY, LOW);
  const int salidas[] = {pin::MI_IN1, pin::MI_IN2, pin::MD_IN1, pin::MD_IN2};
  for (int p : salidas) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  ledcAttach(pin::MI_PWM, PWM_HZ, PWM_BITS);
  ledcAttach(pin::MD_PWM, PWM_HZ, PWM_BITS);
  pinMode(pin::ST_START, INPUT);
  pinMode(pin::ST_KILL, INPUT);
  analogSetAttenuation(ADC_11db);
  pinMode(pin::XSHUT_IZQ, OUTPUT); digitalWrite(pin::XSHUT_IZQ, LOW);
  pinMode(pin::XSHUT_DER, OUTPUT); digitalWrite(pin::XSHUT_DER, LOW);
  Wire.begin(pin::I2C_SDA, pin::I2C_SCL, 400000);
  Wire.setTimeOut(20);
  delay(10);
  tof_ok_izq = iniciar_tof(tof_izq, pin::XSHUT_IZQ, 0x30);
  tof_ok_der = iniciar_tof(tof_der, pin::XSHUT_DER, 0x31);
  Serial.printf("VL53L0X izq %s, der %s\n", tof_ok_izq ? "OK" : "FALLO", tof_ok_der ? "OK" : "FALLO");

  if (arranques_marca != 0x4C484454) { arranques_marca = 0x4C484454; arranques = 0; }
  arranques++;
  motivo_reinicio = texto_reinicio(esp_reset_reason());
  Serial.printf("Arranque %lu, motivo: %s\n", (unsigned long)arranques, motivo_reinicio);

  WiFi.mode(WIFI_AP);
  WiFi.softAP(RED, CLAVE);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // menos potencia de radio = menos picos de corriente (sobra para unos metros)
  servidor.on("/", web_pagina);
  servidor.on("/m", web_mover);
  servidor.begin();
  Serial.printf("Conectate a la red WiFi \"%s\" (clave %s) y abre http://%s\n", RED, CLAVE,
                WiFi.softAPIP().toString().c_str());
  Serial.printf("Bateria %.2f V\n", vbat());
}

void loop() {
  servidor.handleClient();
  leer_serie();
  leer_tof(tof_izq, tof_ok_izq, dist_izq);
  leer_tof(tof_der, tof_ok_der, dist_der);
  if (millis() - t_ultima_orden > T_HOMBRE_MUERTO_MS) { pedido_izq = 0; pedido_der = 0; }
  aplicar(pedido_izq, pedido_der);
  delay(2);
}
