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
// No usa los sensores (es para conducir a mano). Muestra la batería en la página.
// Los motores necesitan la BATERÍA conectada: con solo el USB no se mueven.
#include <WiFi.h>
#include <WebServer.h>
#include "pines.h"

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

WebServer servidor(80);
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
  return limitado ? POT_LIMITE : POT_MAX;
}

void aplicar(float izq, float der) {
  float lim = limite_termico(max(fabsf(izq), fabsf(der)), millis());
  izq = constrain(izq, -lim, lim);
  der = constrain(der, -lim, lim);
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

// ------------------------------------------------------------------ página web
const char PAGINA[] PROGMEM = R"HTML(<!DOCTYPE html><html lang="es"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,user-scalable=no"><title>LHDT robot</title>
<style>body{font-family:sans-serif;background:#111;color:#eee;text-align:center;margin:0;padding:12px;user-select:none}
h1{font-size:20px;margin:6px}#est{font-size:16px;margin:8px}
.g{display:grid;grid-template-columns:repeat(3,90px);gap:8px;justify-content:center;margin:14px}
button{height:90px;font-size:32px;border:0;border-radius:12px;background:#333;color:#eee;touch-action:none}
button.on{background:#c33}input{width:260px}</style></head><body>
<h1>LHDT · Los Hombres de las Tabernas</h1>
<div id="est">Bateria: -- V</div>
<div class="g"><span></span><button id="w">&#9650;</button><span></span>
<button id="a">&#9664;</button><button id="x">&#9632;</button><button id="d">&#9654;</button>
<span></span><button id="s">&#9660;</button><span></span></div>
<div>Velocidad: <span id="vv">50</span> %<br><input id="vel" type="range" min="10" max="100" value="50"></div>
<p>Teclado: flechas o W A S D (combinables). Espacio para parar.<br>Si sueltas, el robot se para.</p>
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
function pinta(){for(const c in k)document.getElementById(c).className=k[c]?'on':''}
let ocupado=false;
setInterval(async()=>{if(ocupado)return;const v=vel.value/100;
 let f=k.w-k.s,g=k.d-k.a;let i,d;
 if(f){i=f;d=f;if(g>0)d=f*0.3;if(g<0)i=f*0.3;}else{i=g*0.6;d=-g*0.6;}
 ocupado=true;try{const r=await fetch('/m?i='+(i*v).toFixed(2)+'&d='+(d*v).toFixed(2),{cache:'no-store'});
 document.getElementById('est').textContent='Bateria: '+(await r.text())+' V';}
 catch(e){document.getElementById('est').textContent='Sin conexion con el robot';}ocupado=false;},100);
</script></body></html>)HTML";

void web_pagina() { servidor.send_P(200, "text/html", PAGINA); }

void web_mover() {
  float i = servidor.arg("i").toFloat(), d = servidor.arg("d").toFloat();
  ordenar(constrain(i, -1.0f, 1.0f), constrain(d, -1.0f, 1.0f));
  servidor.send(200, "text/plain", String(vbat(), 2));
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
  while (!Serial && millis() < 3000) delay(10);
  Serial.println("=== Control WiFi robot v2 LHDT ===");

  pinMode(pin::MOT_STBY, OUTPUT);
  digitalWrite(pin::MOT_STBY, LOW);
  const int salidas[] = {pin::MI_IN1, pin::MI_IN2, pin::MD_IN1, pin::MD_IN2};
  for (int p : salidas) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  ledcAttach(pin::MI_PWM, PWM_HZ, PWM_BITS);
  ledcAttach(pin::MD_PWM, PWM_HZ, PWM_BITS);
  // Los VL53L0X no se usan: se dejan apagados.
  pinMode(pin::XSHUT_IZQ, OUTPUT); digitalWrite(pin::XSHUT_IZQ, LOW);
  pinMode(pin::XSHUT_DER, OUTPUT); digitalWrite(pin::XSHUT_DER, LOW);
  analogSetAttenuation(ADC_11db);

  WiFi.mode(WIFI_AP);
  WiFi.softAP(RED, CLAVE);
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
  if (millis() - t_ultima_orden > T_HOMBRE_MUERTO_MS) { pedido_izq = 0; pedido_der = 0; }
  aplicar(pedido_izq, pedido_der);
  delay(2);
}
