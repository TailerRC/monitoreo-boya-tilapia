#include <Arduino.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <ElegantOTA.h>
#include <PubSubClient.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// ===== TUS VARIABLES GLOBALES =====

// Variables Oficiales de Telemetría (preparadas para futura lectura física de sensores)
float temperatura_agua = 0.0f;  // Sonda sumergible DS18B20 (°C, rango óptimo: 26.0 - 30.0 °C)
float ph_agua = 0.0f;           // Sonda de pH PHE-45P (escala 0-14, rango óptimo: 6.5 - 8.5)
float humedad_interna = 0.0f;   // Sensor interior gabinete ESP32 (% HR, rango seguro: < 70.0% HR)

// Control de Temporización No Bloqueante (Simulación a 1 segundo / 1 Hz)
const unsigned long INTERVALO_SIMULACION = 1000;
unsigned long tiempoUltimaSimulacion = 0;

// Sensor de Temperatura DS18B20 (GPIO 16)
const int pinDatos = 16;
OneWire oneWire(pinDatos);
DallasTemperature sensors(&oneWire);

// Sensor de Humedad (GPIO 35)
const int pinHumedad = 35;
const int valorSeco = 4095;   // Lectura con el sensor completamente seco en el aire
const int valorMojado = 1500; // Lectura con el sensor sumergido en agua o tierra muy mojada

// Sensor de pH-4502C (GPIO 33)
const int pinPH = 33;         // Salida analógica Po del módulo pH-4502C


// Inicialización de WiFi
const char* ssid = "miku";
const char* password = "rodri12345";
// Servidor MQTT Broker Docker Local
const char* mqtt_server = "192.168.137.1"; //IPv4 Red Movil
const int mqtt_port  = 1883;

AsyncWebServer server(80);
WiFiClient esp32Client;
PubSubClient client(esp32Client);

// Funciones
void reconectarMQTT() {
    while (!client.connected()) {
        Serial.print("Conectando al broker...");
        if (client.connect("esp32-tilapias-01")) {   // Client ID único
            Serial.println("OK");
        } else {
            Serial.print("falló, rc=");
            Serial.println(client.state());
            delay(3000);
        }
    }
}

void setup() {
    Serial.begin(115200);

    // ===== SETUP =====


    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid, password);
    Serial.println("");
    unsigned long inicio = millis();
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
        if (millis() - inicio > 20000) {
            ESP.restart();
        }
    }
    Serial.println("");
    Serial.print("Red Conectada: ");
    Serial.println(ssid);
    Serial.print("IP ESP32: ");
    Serial.println(WiFi.localIP());

    server.on("/", WebRequestMethod::HTTP_GET , [](AsyncWebServerRequest *request) {
      request->send(200, "text/plain", "Servidor Encendido, puedes subir tu código");
    });

    // Inicio de Servidor OTA
    ElegantOTA.begin(&server);
    server.begin();
    Serial.print("Servidor OTA Iniciado \n");
    Serial.println("http://" + WiFi.localIP().toString() + "/update");
    // ===== SETUP (SENSORES QUE PUEDAN PRESENTAR FALLAS) =====
    sensors.begin();
    Serial.println("Sensor de Temperatura DS18B20 iniciado en GPIO 19");
    Serial.println("Sensor de Humedad iniciado en GPIO 35");
    Serial.println("Sensor de pH-4502C iniciado en GPIO 34");

    // Prueba de reconocimiento de sensores al inicio
    Serial.println("--- Prueba de Reconocimiento de Sensores ---");
    sensors.requestTemperatures();
    float tempPrueba = sensors.getTempCByIndex(0);
    if (sensors.getDeviceCount() > 0 && tempPrueba != DEVICE_DISCONNECTED_C) {
        Serial.print("[OK] DS18B20 detectado. Temp inicial: ");
        Serial.print(tempPrueba, 2);
        Serial.println(" °C");
    } else {
        Serial.println("[ERROR] DS18B20 no detectado. Revisa cableado o resistencia 4.7k ohm (GPIO 19).");
    }

    int adcPrueba = analogRead(pinHumedad);
    int humPrueba = constrain(map(adcPrueba, valorSeco, valorMojado, 0, 100), 0, 100);
    Serial.print("[INFO] Sensor Humedad (GPIO 35) ADC inicial: ");
    Serial.print(adcPrueba);
    Serial.print(" -> ");
    Serial.print(humPrueba);
    Serial.println(" %");

    int adcPhPrueba = analogRead(pinPH);
    float voltPhPrueba = adcPhPrueba * (3.3f / 4095.0f);
    Serial.print("[INFO] Sensor pH (GPIO 34) ADC inicial: ");
    Serial.print(adcPhPrueba);
    Serial.print(" | Voltaje (Po): ");
    Serial.print(voltPhPrueba, 3);
    Serial.println(" V");
    Serial.println("--------------------------------------------");
    client.setServer(mqtt_server, mqtt_port);

    Serial.println("--- Variables Oficiales Inicializadas ---");
    Serial.print("Temp Agua Inicial: "); Serial.print(temperatura_agua, 1); Serial.println(" °C");
    Serial.print("pH Agua Inicial: "); Serial.print(ph_agua, 2); Serial.println("");
    Serial.print("Humedad Interna Inicial: "); Serial.print(humedad_interna, 1); Serial.println(" %");
    Serial.println("-----------------------------------------");

}

void loop() {
    ElegantOTA.loop();

    // ===== LOOP =====
    if (!client.connected()) reconectarMQTT();
    client.loop();

    // Temporizador no bloqueante: simulación y despacho cada 1000 ms (1 Hz)
    unsigned long tiempoActual = millis();
    if (tiempoActual - tiempoUltimaSimulacion >= INTERVALO_SIMULACION) {
        tiempoUltimaSimulacion = tiempoActual;

        // Lectura real del sensor de temperatura DS18B20
        sensors.requestTemperatures();
        float tempC = sensors.getTempCByIndex(0);
        if (tempC == DEVICE_DISCONNECTED_C) {
            Serial.println("[ERROR] No se detecta el sensor DS18B20. Revisa la resistencia de 4.7k ohm entre 3V3 y Data (GPIO 19).");
        } else {
            temperatura_agua = tempC;
        }

        // Lectura real del sensor de humedad (promedio de 10 muestras ADC)
        long sumaHumedad = 0;
        for (int i = 0; i < 10; i++) {
            sumaHumedad += analogRead(pinHumedad);
            delay(10);
        }
        int lecturaADC = sumaHumedad / 10;
        int porcentajeHumedad = map(lecturaADC, valorSeco, valorMojado, 0, 100);
        humedad_interna = constrain(porcentajeHumedad, 0, 100);

        // Lectura real del sensor de pH-4502C (20 muestras + filtro de mediana + promedio central)
        int muestras[20];
        for (int i = 0; i < 20; i++) {
            muestras[i] = analogRead(pinPH);
            delay(15);
        }
        for (int i = 0; i < 19; i++) {
            for (int j = i + 1; j < 20; j++) {
                if (muestras[i] > muestras[j]) {
                    int temp = muestras[i];
                    muestras[i] = muestras[j];
                    muestras[j] = temp;
                }
            }
        }
        long sumaCentral = 0;
        for (int i = 5; i < 15; i++) {
            sumaCentral += muestras[i];
        }
        float adcPromedio = sumaCentral / 10.0f;
        float voltajePH = adcPromedio * (3.3f / 4095.0f);
        ph_agua = constrain(7.0f + ((2.5f - voltajePH) / 0.18f), 0.0f, 14.0f);

        // Construcción del payload JSON con las 3 variables oficiales
        String payload = "{\"temperatura\":" + String(temperatura_agua, 1) +
                         ",\"ph\":" + String(ph_agua, 2) +
                         ",\"humedad_interna\":" + String(humedad_interna, 1) + "}";

        // Publicación al broker MQTT
        bool enviado = client.publish("tilapias/estanque1/datos", payload.c_str());

        // Reporte local detallado por Monitor Serie (incluye ADC y Po)
        Serial.print("[LOCAL] Temp: ");
        Serial.print(temperatura_agua, 1);
        Serial.print(" °C | Hum Int: ");
        Serial.print(humedad_interna, 1);
        Serial.print(" % (ADC: ");
        Serial.print(lecturaADC);
        Serial.print(") | pH: ");
        Serial.print(ph_agua, 2);
        Serial.print(" (ADC: ");
        Serial.print(adcPromedio, 1);
        Serial.print(" | Po: ");
        Serial.print(voltajePH, 3);
        Serial.println(" V)");

        // Bandera del paquete enviado a MQTT
        Serial.print(enviado ? "[MQTT OK] " : "[MQTT ERROR] ");
        Serial.print("tilapias/estanque1/datos -> ");
        Serial.println(payload);
    }
}