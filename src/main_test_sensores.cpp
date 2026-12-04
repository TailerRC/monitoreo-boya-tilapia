#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// ===== PIN DE SENSOR DS18B20 =====
const int pinDatos = 32; // DS18B20 (OneWire - GPIO 33)

OneWire oneWire(pinDatos);
DallasTemperature sensors(&oneWire);

const unsigned long INTERVALO_LECTURA = 1000;
unsigned long ultimaLectura = 0;

void setup() {
    Serial.begin(115200);
    delay(1000);

    Serial.println("=============================================");
    Serial.println("  TEST SENSOR DE TEMPERATURA DS18B20 (GPIO 33)");
    Serial.println("=============================================");

    pinMode(pinDatos, INPUT_PULLUP);
    sensors.begin();
    sensors.requestTemperatures();
    float tempPrueba = sensors.getTempCByIndex(0);

    if (sensors.getDeviceCount() > 0 && tempPrueba != DEVICE_DISCONNECTED_C) {
        Serial.print("[OK] DS18B20 (GPIO 33) detectado. Temp: ");
        Serial.print(tempPrueba, 2);
        Serial.println(" °C");
    } else {
        Serial.println("[ERROR] DS18B20 (GPIO 33) no detectado. Revisa cableado o resistencia pull-up 4.7k ohm.");
    }
    Serial.println("=============================================");
}

void loop() {
    unsigned long ahora = millis();
    if (ahora - ultimaLectura < INTERVALO_LECTURA) {
        return;
    }
    ultimaLectura = ahora;

    sensors.requestTemperatures();
    float tempC = sensors.getTempCByIndex(0);

    if (tempC == DEVICE_DISCONNECTED_C) {
        Serial.println("Temp: [ERROR DS18B20 DESCONECTADO]");
    } else {
        Serial.print("DS18B20 Temp: ");
        Serial.print(tempC, 2);
        Serial.println(" °C");
    }
}
