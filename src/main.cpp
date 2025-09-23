
#include <Arduino.h>
#include <Adafruit_SH110X.h>
#include <Wire.h>
#include <DHT.h>

// ===== Clase Device (Device.h/.cpp fusionados) =====
class Device {
public:
  Device(int w, int h, int reset, int pinSensor, int model)
      : _display(w, h, &Wire, reset), _sensor(pinSensor, model) {}

  void begin() {
    _display.begin(0x3c, true);
    _display.setTextSize(1);
    _display.setTextColor(SH110X_WHITE);
    _sensor.begin();
  }

  void showDisplay(const char *text) {
    _display.clearDisplay();
    _display.setCursor(0, 0);
    _display.print(text);
    _display.display();
  }

  float readTemp() { return _sensor.readTemperature(); }
  float readHum()  { return _sensor.readHumidity(); }

private:
  Adafruit_SH1106G _display;
  DHT _sensor;
};

// ===== Pines =====
const short LED_VENT    = 4;
const short LED_RIEGO   = 2;
const short POTE        = 13;
const short BUTTON_PIN  = 33;
const short PIN_SENSOR  = 14;

// ===== Objeto principal =====
Device _device(128, 64, -1, PIN_SENSOR, DHT22);

// ===== Estado global =====
int   pantallaActual = 1; // 1: temp, 2: humedad, 3: estado
bool  estadoVentilacion = false;
bool  estadoRiego       = false;
unsigned long ultimoTiempoRiego = 0;
bool  estadoLedRiego    = false;

// Forzados manuales
bool forzarVent  = false;
bool forzarRiego = false;

// Modo de referencia de temperatura y humedad
bool  tempRefManual    = false; // false=AUTO(pot), true=MAN(Serie)
bool  humUmbralManual  = true;  // true=fijo; H AUTO lo pone en aleatorio

// Referencias
float tempReferencia = 25.0f; // inicial
int   humedadUmbral  = 50;    // se define en setup

// Últimas lecturas válidas
float ultimaTemp     = NAN;
float ultimaHum      = NAN;

// Lecturas DHT temporizadas
unsigned long ultimaLectura = 0;
const unsigned long intervaloLectura = 2000; // 2s

void setup() {
  Serial.begin(115200);
  pinMode(LED_VENT, OUTPUT);
  pinMode(LED_RIEGO, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  _device.begin();
  randomSeed(analogRead(0));
  humedadUmbral = random(40, 61);
  humUmbralManual = true; // arrancamos con el random como valor fijo inicial

  char boot[64];
  sprintf(boot, "Sistema iniciado\nUmbral: %d%%", humedadUmbral);
  _device.showDisplay(boot);
  delay(2000); // estabilizar DHT

  // Instructivo por Serie (no en OLED)
  Serial.println("Comandos Serie (115200):");
  Serial.println("  T 27    -> Temp. ref MAN = 27C");
  Serial.println("  T AUTO  -> Temp. ref AUTO (potenciometro)");
  Serial.println("  H 50    -> Umbral humedad = 50%");
  Serial.println("  H AUTO  -> Umbral aleatorio (AUTO)");
  Serial.println("  VENT ON / VENT OFF");
  Serial.println("  RIEGO ON / RIEGO OFF");
}

void loop() {
  // === 1) Leer sensores cada 2s ===
  if (millis() - ultimaLectura >= intervaloLectura) {
    ultimaLectura = millis();

    float t = _device.readTemp();
    float h = _device.readHum();

    if (!isnan(t) && !isnan(h)) {
      ultimaTemp = t;
      ultimaHum  = h;
    } else {
      Serial.println("Lectura invalida, reintento...");
    }
  }

  // si aún no hay datos válidos, no seguimos
  if (isnan(ultimaTemp) || isnan(ultimaHum)) return;

  // === 2) Actualizar referencias (AUTO/MAN) ===
  if (!tempRefManual) { // AUTO -> potenciómetro
    int potValue = analogRead(POTE);
    tempReferencia = map(potValue, 0, 4095, 15, 35);
  }

  // === 3) Control ventilación ===
  if (!forzarVent) {
    if (ultimaTemp > tempReferencia) {
      if (!estadoVentilacion) {
        Serial.println("Ventilacion ACTIVADA");
        estadoVentilacion = true;
      }
      digitalWrite(LED_VENT, HIGH);
    } else {
      if (estadoVentilacion) {
        Serial.println("Ventilacion DESACTIVADA");
        estadoVentilacion = false;
      }
      digitalWrite(LED_VENT, LOW);
    }
  } else {
    digitalWrite(LED_VENT, HIGH); // forzado ON
  }

  // === 4) Control riego ===
  if (!forzarRiego) {
    if (ultimaHum < humedadUmbral) {
      if (!estadoRiego) {
        Serial.println("Riego ACTIVADO");
        estadoRiego = true;
        estadoLedRiego = true;
        digitalWrite(LED_RIEGO, HIGH);
        ultimoTiempoRiego = millis();
      }
      // parpadeo 500ms
      if (millis() - ultimoTiempoRiego > 500) {
        estadoLedRiego = !estadoLedRiego;
        digitalWrite(LED_RIEGO, estadoLedRiego);
        ultimoTiempoRiego = millis();
      }
    } else {
      if (estadoRiego) {
        Serial.println("Riego DESACTIVADO");
        estadoRiego = false;
      }
      digitalWrite(LED_RIEGO, LOW);
    }
  } else {
    digitalWrite(LED_RIEGO, HIGH); // forzado ON
  }

  // === 5) Botón: alternar pantallas (1..3) ===
  static int lastButtonState = HIGH;
  int lectura = digitalRead(BUTTON_PIN);
  if (lectura == LOW && lastButtonState == HIGH) {
    pantallaActual++;
    if (pantallaActual > 3) pantallaActual = 1;
    Serial.print("Cambio a Pantalla ");
    Serial.println(pantallaActual);
    delay(200); // anti-rebote
  }
  lastButtonState = lectura;

  // === 6) Comandos por Serie ===
  if (Serial.available()) {
    String raw = Serial.readStringUntil('\n');
    raw.trim();
    String up = raw; up.toUpperCase();

    if (up.startsWith("T ")) {
      if (up == "T AUTO") {
        tempRefManual = false;
        Serial.println("Temp. ref -> AUTO (potenciometro)");
      } else {
        tempReferencia = raw.substring(2).toFloat();
        tempRefManual = true;
        Serial.print("Temp. ref (MAN): ");
        Serial.println(tempReferencia);
      }
    }
    else if (up.startsWith("H ")) {
      if (up == "H AUTO") {
        humedadUmbral = random(40, 61);
        humUmbralManual = false;
        Serial.print("Umbral humedad AUTO -> ");
        Serial.println(humedadUmbral);
      } else {
        humedadUmbral = raw.substring(2).toInt();
        humUmbralManual = true;
        Serial.print("Umbral humedad (MAN): ");
        Serial.println(humedadUmbral);
      }
    }
else if (up == "VENT ON") {
  forzarVent = true;
  estadoVentilacion = true;           // <-- mantener estado coherente
  digitalWrite(LED_VENT, HIGH);       // <-- efecto inmediato
  Serial.println("Ventilacion FORZADA ON");
}
else if (up == "VENT OFF") {
  forzarVent = false;                 // vuelve a automatico
  // Apagar inmediatamente; si el automatico la necesita, la reencendera
  estadoVentilacion = false;
  digitalWrite(LED_VENT, LOW);        // <-- efecto inmediato
  Serial.println("Ventilacion forzada OFF (automatico)");
}
else if (up == "RIEGO ON") {
  forzarRiego = true;
  estadoRiego = true;                 // <-- mantener estado coherente
  estadoLedRiego = true;              // si querés que quede fijo, desactiva parpadeo
  digitalWrite(LED_RIEGO, HIGH);      // <-- efecto inmediato
  Serial.println("Riego FORZADO ON");
}
else if (up == "RIEGO OFF") {
  forzarRiego = false;                // vuelve a automatico
  // Apagar inmediatamente; si el automatico lo necesita, lo reencendera
  estadoRiego = false;
  estadoLedRiego = false;
  digitalWrite(LED_RIEGO, LOW);       // <-- efecto inmediato
  Serial.println("Riego forzado OFF (automatico)");
}

  // === 7) Render de pantallas en OLED ===
  char buf[180];

  if (pantallaActual == 1) {
    // Pantalla 1: Temperatura
    snprintf(buf, sizeof(buf),
      "== TEMPERATURA ==\n"
      "Actual: %.1f C\n"
      "Ref: %.1f C (%s)\n"
      "Vent: %s",
      ultimaTemp, tempReferencia,
      tempRefManual ? "MAN" : "AUTO",
      (estadoVentilacion || forzarVent) ? "ON" : "OFF");
  }
  else if (pantallaActual == 2) {
    // Pantalla 2: Humedad
    snprintf(buf, sizeof(buf),
      "== HUMEDAD ==\n"
      "Actual: %.1f %%\n"
      "Umbral: %d %% (%s)\n"
      "Riego: %s",
      ultimaHum, humedadUmbral,
      humUmbralManual ? "MAN" : "AUTO",
      (estadoRiego || forzarRiego) ? "ON" : "OFF");
  }
  else { // pantallaActual == 3
    // Pantalla 3: Estado completo
    snprintf(buf, sizeof(buf),
      "== ESTADO ==\n"
      "T: %.1fC  Ref: %.1f(%s)\n"
      "H: %.1f%% Um: %d(%s)\n"
      "Vent:%s  Riego:%s",
      ultimaTemp, tempReferencia, (tempRefManual ? "M" : "A"),
      ultimaHum,  humedadUmbral,  (humUmbralManual ? "M" : "A"),
      (estadoVentilacion || forzarVent) ? "ON" : "OFF",
      (estadoRiego       || forzarRiego) ? "ON" : "OFF");
  }

  _device.showDisplay(buf);
}
