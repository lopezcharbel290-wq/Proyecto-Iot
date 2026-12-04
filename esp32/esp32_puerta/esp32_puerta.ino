  /*
  Estación ESP32 (exterior / puerta) — Sistema inteligente de seguridad para la entrada del hogar

  Sensores:
    HC-SR04  Trig -> GPIO 5, Echo -> GPIO 19 (con divisor 1k/2k), VCC -> 5V
    TTP223   I/O  -> GPIO 21, VCC -> 3.3V

  Publica por MQTT (formato acordado con el servidor):
    iot/esp32-01/distancia  {"estacion":"esp32-01","sensor":"distancia","valor":42.5,"unidad":"cm"}
    iot/esp32-01/tactil     {"estacion":"esp32-01","sensor":"tactil","valor":1,"unidad":"bool"}

  Librería necesaria: PubSubClient (Nick O'Leary) — Arduino IDE > Library Manager.
  Placa: "ESP32 Dev Module" (paquete esp32 de Espressif).
*/
#include <WiFi.h>
#include <PubSubClient.h>

// ======== CAMBIA ESTO ========
const char* WIFI_SSID     = "CHARBEL6760";      // red de 2.4 GHz (el ESP32 no ve redes de 5 GHz)
const char* WIFI_PASSWORD = "O6354q38";
const char* MQTT_SERVER   = "192.168.137.1";          // IPv4 de la compu con Docker (ipconfig)
const int   MQTT_PORT     = 1883;

// 1 = solo imprime lecturas en el Monitor Serie (para probar el circuito sin Wi-Fi ni Docker)
// 0 = además publica por MQTT al servidor
#define SOLO_SERIAL 0
// =============================

const char* ESTACION = "esp32-01";

const int PIN_TRIG   = 18;
const int PIN_ECHO   = 19;
const int PIN_TACTIL = 17;

const unsigned long INTERVALO_MS = 500;   // envío periódico
const float DIST_MAX_CM = 400.0;           // sin eco = "lejos"

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

unsigned long ultimoEnvio = 0;
int tactilAnterior = -1;

// ---------- Sensores ----------
float medirUnaVez() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long us = pulseIn(PIN_ECHO, HIGH, 30000);  // 30 ms ≈ 5 m
  if (us == 0) return DIST_MAX_CM;
  float cm = us / 58.0;
  return cm > DIST_MAX_CM ? DIST_MAX_CM : cm;
}

float medirDistancia() {
  // Mediana de 3 lecturas para quitar picos falsos
  float a = medirUnaVez(); delay(30);
  float b = medirUnaVez(); delay(30);
  float c = medirUnaVez();
  if ((a <= b && b <= c) || (c <= b && b <= a)) return b;
  if ((b <= a && a <= c) || (c <= a && a <= b)) return a;
  return c;
}

// Táctil con antirrebote: solo cambia si la lectura se mantiene estable 50 ms.
// Así un cable suelto o ruido no inunda el Monitor Serie con cambios falsos.
int tactilEstable = 0;
int tactilCrudoAnterior = 0;
unsigned long tactilCambioMs = 0;

int leerTactil() {
  int crudo = digitalRead(PIN_TACTIL) == HIGH ? 1 : 0;  // TTP223 en modo normal: HIGH al tocar
  if (crudo != tactilCrudoAnterior) {
    tactilCrudoAnterior = crudo;
    tactilCambioMs = millis();
  }
  if (millis() - tactilCambioMs >= 50) {
    tactilEstable = crudo;
  }
  return tactilEstable;
}

// ---------- Red ----------
// Lista las redes que ve el ESP32: sirve para confirmar el nombre exacto y que sea 2.4 GHz.
void escanearRedes() {
  Serial.println("Buscando redes Wi-Fi...");
  int n = WiFi.scanNetworks();
  bool encontrada = false;
  for (int i = 0; i < n; i++) {
    Serial.printf("  [%d] \"%s\"  señal %d dBm  canal %d\n",
                  i + 1, WiFi.SSID(i).c_str(), WiFi.RSSI(i), WiFi.channel(i));
    if (WiFi.SSID(i) == WIFI_SSID) encontrada = true;
  }
  if (n <= 0) Serial.println("  (no se encontró ninguna red)");
  if (!encontrada) {
    Serial.printf("  >> NO aparece \"%s\". Revisa que el nombre sea idéntico (espacios, mayúsculas)\n", WIFI_SSID);
    Serial.println("     y que la zona de cobertura esté en 2.4 GHz.");
  }
  WiFi.scanDelete();
}

void conectarWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.printf("Conectando a Wi-Fi \"%s\"", WIFI_SSID);
  WiFi.disconnect(true);   // cancela el intento anterior (evita "sta is connecting, cannot set config")
  delay(200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < 15000) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\nWi-Fi OK. IP del ESP32: %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.printf("\nNo se pudo conectar al Wi-Fi (codigo %d). Revisa nombre, contraseña y que sea 2.4 GHz.\n",
                  WiFi.status());
  }
}

void conectarMQTT() {
  if (mqtt.connected() || WiFi.status() != WL_CONNECTED) return;
  Serial.printf("Conectando a MQTT %s:%d ... ", MQTT_SERVER, MQTT_PORT);
  if (mqtt.connect("esp32-01")) {
    Serial.println("OK");
  } else {
    Serial.printf("falló (estado %d). Revisa la IP, Docker y el Firewall (puerto 1883).\n", mqtt.state());
  }
}

void publicar(const char* sensor, float valor, const char* unidad) {
  char topico[48];
  char payload[128];
  snprintf(topico, sizeof(topico), "iot/%s/%s", ESTACION, sensor);
  snprintf(payload, sizeof(payload),
           "{\"estacion\":\"%s\",\"sensor\":\"%s\",\"valor\":%.1f,\"unidad\":\"%s\"}",
           ESTACION, sensor, valor, unidad);
  if (!SOLO_SERIAL && mqtt.connected()) {
    mqtt.publish(topico, payload);
  }
  Serial.printf("%s -> %s\n", topico, payload);
}

// ---------- Programa ----------
void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_TACTIL, INPUT_PULLDOWN);  // si el cable se suelta, lee 0 en vez de ruido
  digitalWrite(PIN_TRIG, LOW);

  Serial.println("\n=== Estación ESP32 (puerta) ===");
  if (!SOLO_SERIAL) {
    mqtt.setServer(MQTT_SERVER, MQTT_PORT);
    WiFi.mode(WIFI_STA);
    escanearRedes();
    conectarWiFi();
    conectarMQTT();
  } else {
    Serial.println("Modo SOLO_SERIAL: no se usa Wi-Fi ni MQTT.");
  }
}

void loop() {
  if (!SOLO_SERIAL) {
    static unsigned long ultimoIntento = 0;
    if ((WiFi.status() != WL_CONNECTED || !mqtt.connected()) && millis() - ultimoIntento > 10000) {
      ultimoIntento = millis();
      conectarWiFi();
      conectarMQTT();
    }
    mqtt.loop();
  }

  // El táctil se manda al momento en que cambia (un toque dura poco)
  int tactil = leerTactil();
  if (tactil != tactilAnterior) {
    tactilAnterior = tactil;
    publicar("tactil", tactil, "bool");
  }

  // Envío periódico de ambos sensores
  if (millis() - ultimoEnvio >= INTERVALO_MS) {
    ultimoEnvio = millis();
    publicar("distancia", medirDistancia(), "cm");
    publicar("tactil", tactil, "bool");
  }

  delay(20);
}
