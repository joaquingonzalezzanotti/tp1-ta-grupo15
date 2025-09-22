#include "Device.h"

// Pines
const short LED_VENT = 4;
const short LED_RIEGO = 2;
const short POTE = 13;
const short BUTTON_PIN = 33;
const short PIN_SENSOR = 14;

Device _device(128, 64, -1, PIN_SENSOR, DHT22);

// Variables globales
int humedadUmbral;
int pantallaActual = 1; // 1: temp/hum, 2: estado, 3: control manual
bool estadoVentilacion = false;
bool estadoRiego = false;
unsigned long ultimoTiempoRiego = 0;
bool estadoLedRiego = false;

// Flags para control manual
bool forzarVent = false;
bool forzarRiego = false;

// Referencias
float tempReferencia = 25; // valor inicial
float ultimaTemp = NAN;
float ultimaHum = NAN;

// Para control de lecturas
unsigned long ultimaLectura = 0;
const unsigned long intervaloLectura = 2000; // 2 segundos

void setup()
{
  Serial.begin(115200);
  pinMode(LED_VENT, OUTPUT);
  pinMode(LED_RIEGO, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  _device.begin();
  randomSeed(analogRead(0));
  humedadUmbral = random(40, 61);

  Serial.print("Umbral humedad: ");
  Serial.println(humedadUmbral);

  char buffer[64];
  sprintf(buffer, "Sistema iniciado\nUmbral: %d%%", humedadUmbral);
  _device.showDisplay(buffer);
  delay(2000); // tiempo extra para que el DHT22 se estabilice

  Serial.println("Comandos disponibles:");
  Serial.println("T <valor>   -> Fijar temp. referencia (15-35)");
  Serial.println("H <valor>   -> Fijar humedad umbral (%)");
  Serial.println("VENT ON/OFF -> Forzar ventilacion");
  Serial.println("RIEGO ON/OFF -> Forzar riego");
}

void loop()
{
  // === Lectura de sensores cada 2 segundos ===
  if (millis() - ultimaLectura >= intervaloLectura)
  {
    ultimaLectura = millis();

    float temp = _device.readTemp();
    float hum = _device.readHum();

    if (!isnan(temp) && !isnan(hum))
    {
      ultimaTemp = temp;
      ultimaHum = hum;
    }
    else
    {
      Serial.println("Lectura inválida, reintentando...");
    }
  }

  // Si todavía no hay datos válidos, no hacemos nada
  if (isnan(ultimaTemp) || isnan(ultimaHum))
    return;

  // === Potenciómetro solo si no hay forzado manual ===
  int potValue = analogRead(POTE);
  if (!forzarVent)
  {
    tempReferencia = map(potValue, 0, 4095, 15, 35);
  }

  // === Control ventilación ===
  if (!forzarVent)
  {
    if (ultimaTemp > tempReferencia)
    {
      if (!estadoVentilacion)
      {
        Serial.println("Ventilacion ACTIVADA");
        estadoVentilacion = true;
      }
      digitalWrite(LED_VENT, HIGH);
    }
    else
    {
      if (estadoVentilacion)
      {
        Serial.println("Ventilacion DESACTIVADA");
        estadoVentilacion = false;
      }
      digitalWrite(LED_VENT, LOW);
    }
  }
  else
  {
    digitalWrite(LED_VENT, HIGH); // forzado ON
  }

  // === Control riego ===
  if (!forzarRiego)
  {
    if (ultimaHum < humedadUmbral)
    {
      if (!estadoRiego)
      {
        Serial.println("Riego ACTIVADO");
        estadoRiego = true;
        estadoLedRiego = true;
        digitalWrite(LED_RIEGO, HIGH);
        ultimoTiempoRiego = millis();
      }

      // Parpadeo cada 500 ms
      if (millis() - ultimoTiempoRiego > 500)
      {
        estadoLedRiego = !estadoLedRiego;
        digitalWrite(LED_RIEGO, estadoLedRiego);
        ultimoTiempoRiego = millis();
      }
    }
    else
    {
      if (estadoRiego)
      {
        Serial.println("Riego DESACTIVADO");
        estadoRiego = false;
      }
      digitalWrite(LED_RIEGO, LOW);
    }
  }
  else
  {
    digitalWrite(LED_RIEGO, HIGH); // forzado ON
  }

  // === Botón cambio pantalla ===
  static int lastButtonState = HIGH;
  int lecturaActual = digitalRead(BUTTON_PIN);
  if (lecturaActual == LOW && lastButtonState == HIGH)
  {
    pantallaActual++;
    if (pantallaActual > 3)
      pantallaActual = 1;

    Serial.print("Cambio a Pantalla ");
    Serial.println(pantallaActual);
    delay(200); // anti-rebote
  }
  lastButtonState = lecturaActual;

  // === Leer comandos Serial ===
  if (Serial.available())
  {
    String input = Serial.readStringUntil('\n');
    input.trim();
    input.toUpperCase();

    if (input.startsWith("T "))
    {
      tempReferencia = input.substring(2).toFloat();
      Serial.print("Nueva temp. ref: ");
      Serial.println(tempReferencia);
    }
    else if (input.startsWith("H "))
    {
      humedadUmbral = input.substring(2).toInt();
      Serial.print("Nuevo umbral humedad: ");
      Serial.println(humedadUmbral);
    }
    else if (input == "VENT ON")
    {
      forzarVent = true;
      digitalWrite(LED_VENT, HIGH);
      Serial.println("Ventilacion FORZADA ON");
    }
    else if (input == "VENT OFF")
    {
      forzarVent = false;
      Serial.println("Ventilacion forzada OFF, vuelve a automatico");
    }
    else if (input == "RIEGO ON")
    {
      forzarRiego = true;
      digitalWrite(LED_RIEGO, HIGH);
      Serial.println("Riego FORZADO ON");
    }
    else if (input == "RIEGO OFF")
    {
      forzarRiego = false;
      Serial.println("Riego forzado OFF, vuelve a automatico");
    }
    else
    {
      Serial.println("Comando no reconocido");
    }
  }

  // === Mostrar en OLED ===
  char buffer[128];
  if (pantallaActual == 1)
  {
    snprintf(buffer, sizeof(buffer),
             "== TEMPERATURA ==\nActual: %.1f C\nRef: %.1f C\nVent: %s",
             ultimaTemp, tempReferencia,
             (estadoVentilacion || forzarVent) ? "ON" : "OFF");
  }
  else if (pantallaActual == 2)
  {
    snprintf(buffer, sizeof(buffer),
             "== ESTADO ==\nTemp: %.1f C\nHum: %.1f %%\nVent: %s\nRiego: %s",
             ultimaTemp, ultimaHum,
             (estadoVentilacion || forzarVent) ? "ON" : "OFF",
             (estadoRiego || forzarRiego) ? "ON" : "OFF");
  }
  else if (pantallaActual == 3)
  {
    snprintf(buffer, sizeof(buffer),
             "== CONTROL MANUAL ==\nTemp ref: %.1f\nHum umbral: %d\nForz Vent: %s\nForz Riego: %s",
             tempReferencia, humedadUmbral,
             forzarVent ? "ON" : "AUTO",
             forzarRiego ? "ON" : "AUTO");
  }

  _device.showDisplay(buffer);
}
