#include <Wire.h>
#include <Adafruit_CCS811.h>
#include <HardwareSerial.h>
#include <math.h>
#include <WiFi.h>
#include <HTTPClient.h>

//WiFi Network
char WIFI_SSID[] = "Nombre Red";
char WIFI_PASS[] = "Contrasenia";

//Servidor Flask
const char* serverURL =
    "http://IP:PORT/api/measurements";

const int DEVICE_ID = 1;

// Estado de la comunicacion
bool servidorDisponible = false;
unsigned long ultimoEnvioExitoso = 0;
const unsigned long limiteServidor = 60000;

// SENSORES
Adafruit_CCS811 ccs;
HardwareSerial sdsSerial(2);

float pm25 = 0; 
float pm10 = 0;
uint16_t co2 = 0;
uint16_t cov = 0;

//CCS811
const int SDA_PIN = 21;
const int SCL_PIN = 22;

//SDS011
const int SDS_RX = 16;
const int SDS_TX = 17;

//LEDS INDICADORES
const int LED_ESP32 = 18;
const int LED_WIFI = 19;
const int LED_CCS811 = 23;
const int LED_SDS011 = 26;
const int LED_PROCESS = 27;
const int LED_ALERT = 32;
const int relePin = 25;
const int LED_SERVER = 33;

//ESTADO
bool releActivo = false;
bool ccsInicializado = false;
bool ccsDisponible = false;
bool sdsDisponible = false;

// Estado de LEDs
bool estadoLED_ESP32 = false;
bool estadoLED_WIFI = false;
bool procesando = false;

//Tiempo de procesamiento
unsigned long tiempoAnterior = 0;
const unsigned long intervalo = 30000;

// Tiempos de sensores
unsigned long ultimaLecturaCCS = 0;
unsigned long ultimaLecturaSDS = 0;
const unsigned long limiteSensor = 5000;

// Tiempos de LEDs
unsigned long tiempoLED_ESP32 = 0;
unsigned long tiempoLED_WIFI = 0;
unsigned long tiempoLED_Process = 0;

// Reconexion WiFi
unsigned long ultimoIntentoWiFi = 0;
const unsigned long intervaloWiFi = 10000;

// RED NEURONAL
const int N_IN = 12; //Entradas
const int N_HID = 8; //Neuronas ocultas

const int K_HISTORY = 3;
const int N_SENSORS = 4;

float historial[K_HISTORY][N_SENSORS] = {0};

int muestrasGuardadas = 0;

//Peso W1
const float W1[N_HID][N_IN] = {
  { -0.082569, -0.139482, -0.175218, -0.137994, 0.277938, 0.000675, 0.045039, -0.112290, 0.071224, -0.241474, -0.083963, 0.162025 },
  { 0.222326, -0.094094, -0.080586, -0.065882, 0.132446, -0.020804, -0.300634, -0.102202, -0.045780, -0.096775, 0.028603, -0.110886 },
  { 0.090324, -0.131786, -0.019417, -0.018200, -0.096590, -0.173284, -0.231631, 0.020445, -0.049228, 0.054822, 0.032556, -0.278507 },
  { 0.017532, -0.182103, -0.019822, 0.170027, 0.069174, 0.247604, -0.267784, -0.180306, -0.124428, -0.260994, -0.263917, -0.223802 },
  { -0.071083, -0.076460, 0.354471, 0.297787, -0.341886, -0.120766, 0.104742, 0.014378, -0.189426, 0.028043, -0.020841, -0.179855 },
  { 0.125513, 0.115259, 0.040944, 0.057140, -0.223656, 0.303235, 0.281316, 0.078429, 0.326854, 0.226493, -0.058863, 0.206525 },
  { -0.050879, -0.239818, -0.230715, -0.068473, 0.251543, -0.190564, 0.127302, 0.066535, -0.090668, 0.056020, -0.278159, -0.267778 },
  { 0.220800, 0.271615, 0.193691, 0.318131, -0.052978, 0.167878, 0.233171, 0.318457, -0.182660, 0.210224, -0.222716, -0.175350 }
};

//Error b1
const float b1[N_HID] = {
  -0.240641, 0.078635, -0.170983, -0.211090, 0.117153, -0.218190, -0.123788, 0.065669
};

//Peso W2
const float W2[N_HID] = {
  -0.161613, -0.073358, 0.231498, 0.261169, -0.170530, 0.070020, 0.286629, 0.433537
};

//Error b2
const float b2 = -0.054055;

//Activaciones
float relu(float x) { return x > 0 ? x : 0; }
float sigmoid(float x) { return 1.0 / (1.0 + exp(-x)); }

//Predicción
float nn_predict(const float in_raw[]) {
  float h[N_HID];
  for (int j = 0; j < N_HID; j++) {
    float s = b1[j];
    for (int i = 0; i < N_IN; i++) s += W1[j][i] * in_raw[i];
    h[j] = relu(s);
  }

  float o = b2;
  for (int j = 0; j < N_HID; j++) o += W2[j] * h[j];

  return sigmoid(o);
}

float norm(float x, float a, float b) {
  if (x < a) x = a;
  if (x > b) x = b;
  return (x - a) / (b - a);
}

void actualizarHistorial() {

    // Desplazar las mediciones anteriores
    for (int i = 0; i < K_HISTORY - 1; i++) {
        for (int j = 0; j < N_SENSORS; j++) {
            historial[i][j] = historial[i + 1][j];
        }
    }

    // Guardar la medición actual
    historial[2][0] = norm(co2, 400, 2000);
    historial[2][1] = norm(cov, 0, 2000);
    historial[2][2] = norm(pm25, 0, 150);
    historial[2][3] = norm(pm10, 0, 150);

    if (muestrasGuardadas < K_HISTORY) {
        muestrasGuardadas++;
    }
}

void construirEntradas(float in[]) {

    int indice = 0;

    for (int i = 0; i < K_HISTORY; i++) {
        for (int j = 0; j < N_SENSORS; j++) {

            in[indice] = historial[i][j];
            indice++;
        }
    }
}

void actualizarLEDs() {
    unsigned long ahora = millis();
    // LED ESP32: parpadea cada 500 ms
    if(ahora - tiempoLED_ESP32 >= 500){
        tiempoLED_ESP32 = ahora;
        estadoLED_ESP32 = !estadoLED_ESP32;
        digitalWrite(LED_ESP32, estadoLED_ESP32);
    }

    // LED WiFi
    if(WiFi.status() == WL_CONNECTED){
        digitalWrite(LED_WIFI, HIGH);

    } else{
        if(ahora - tiempoLED_WIFI >= 250){
            tiempoLED_WIFI = ahora;
            estadoLED_WIFI = !estadoLED_WIFI;
            digitalWrite(LED_WIFI, estadoLED_WIFI);
        }
    }

    // LED CCS811
    digitalWrite(LED_CCS811, ccsDisponible && ahora - ultimaLecturaCCS <= limiteSensor);

    // LED SDS011
    digitalWrite(LED_SDS011, sdsDisponible && ahora - ultimaLecturaSDS <= limiteSensor);

    // LED PROCESS
    if(procesando && ahora - tiempoLED_Process >= 1000){
        digitalWrite(LED_PROCESS, LOW);
        procesando = false;
    }

    // LED ALERT
    digitalWrite(LED_ALERT, releActivo);
    // LED SERVER
    digitalWrite(LED_SERVER, servidorDisponible && WiFi.status() == WL_CONNECTED && ahora - ultimoEnvioExitoso <= limiteServidor);
}

void gestionarWiFi() {
    static bool conectadoAnterior = false;
    bool conectado = WiFi.status() == WL_CONNECTED;

    unsigned long ahora = millis();

    if(conectado){
        if(!conectadoAnterior){
            Serial.println("WiFi conectado");
            Serial.print("Direccion IP: ");
            Serial.println(WiFi.localIP());
        }
    } else{
        if(conectadoAnterior){
            Serial.println("Conexion WiFi perdida");
        }
        if(ahora - ultimoIntentoWiFi >= intervaloWiFi){
            ultimoIntentoWiFi = ahora;
            Serial.println("Reconectando a WiFi...");
            WiFi.reconnect();
        }
    }
    conectadoAnterior = conectado;
}

void leerSensores() {

    // Leer SDS011
    if (leerSDS011()) {

        sdsDisponible = true;
        ultimaLecturaSDS = millis();
    }

    // Leer CCS811
    if (ccsInicializado && ccs.available()) {

        if (!ccs.readData()) {

            co2 = ccs.geteCO2();
            cov = ccs.getTVOC();

            ccsDisponible = true;
            ultimaLecturaCCS = millis();

        } else {

            ccsDisponible = false;
        }
    }

    // Verificar antiguedad de las mediciones
    unsigned long ahora = millis();

    if(ahora - ultimaLecturaCCS > limiteSensor){
        ccsDisponible = false;
    }

    if(ahora - ultimaLecturaSDS > limiteSensor){
        sdsDisponible = false;
    }
}

void controlarRelevador(float p) {
    if(p > 0.50){
        releActivo = true;
    } else if(p < 0.49){
        releActivo = false;
    }

    digitalWrite(relePin, releActivo ? LOW : HIGH);
}

void mostrarDatos(float p) {
    Serial.println("---Purifiador---");

    Serial.print("eCO2: ");
    Serial.print(co2);
    Serial.println(" ppm");

    Serial.print("TVOC: ");
    Serial.print(cov);
    Serial.println(" ppb");

    Serial.print("PM2.5: ");
    Serial.print(pm25);
    Serial.println(" ug/m3");

    Serial.print("PM10: ");
    Serial.print(pm10);
    Serial.println(" ug/m3");

    Serial.print("Prediccion: ");
    Serial.println(p, 6);

    Serial.print("Relevador: ");
    Serial.println(releActivo ? "ENCENDIDO" : "APAGADO");

    Serial.print("WiFi: ");
    Serial.println(WiFi.status() == WL_CONNECTED ? "CONECTADO" : "DESCONECTADO");
    Serial.println("------------------");
}

String construirJSON(float p) {
    String json = "{";

    json += "\"device_id\":";
    json += String(DEVICE_ID);
    json += ",";

    json += "\"eco2\":";
    json += String(co2);
    json += ",";

    json += "\"tvoc\":";
    json += String(cov);
    json += ",";

    json += "\"pm25\":";
    json += String(pm25, 2);
    json += ",";

    json += "\"pm10\":";
    json += String(pm10, 2);
    json += ",";

    json += "\"prediction\":";
    json += String(p, 6);
    json += ",";

    json += "\"relay\":";
    json += (releActivo ? "true" : "false");

    json += "}";

    return json;
}

void enviarDatos(float p) {
    // Verificar conexion WiFi
    if(WiFi.status() != WL_CONNECTED){
        Serial.println("Error: WiFi desconectado");
        servidorDisponible = false;
        return;
    }

    // Crear cliente HTTP
    HTTPClient http;

    // Configurar servidor
    http.begin(serverURL);
    http.setConnectTimeout(3000);
    http.setTimeout(3000);

    // Indicar el formato de los datos
    http.addHeader("Content-Type", "application/json");

    // Construir mensaje
    String json = construirJSON(p);

    Serial.println("Enviando datos al servidor...");
    Serial.println(json);

    // Realizar peticion POST
    int httpCode = http.POST(json);

    Serial.print("Codigo HTTP: ");
    Serial.println(httpCode);

    // Verificar respuesta del servidor
    if(httpCode == 201){
        servidorDisponible = true;
        ultimoEnvioExitoso = millis();
        Serial.println("Medicion almacenada en MySQL");
    } else{
        servidorDisponible = false;
        Serial.println("Error al guardar medicion");
    }

    // Mostrar respuesta
    if(httpCode > 0){
        String respuesta = http.getString();
        Serial.println(respuesta);
    } else{
        Serial.println(http.errorToString(httpCode));
    }

    // Cerrar conexion HTTP
    http.end();
}

void procesarDatos() {

    unsigned long ahora = millis();

    if (ahora - tiempoAnterior < intervalo) {
        return;
    }

    tiempoAnterior = ahora;

    if (!ccsDisponible || !sdsDisponible) {
        Serial.println("Sensores no disponibles");

        muestrasGuardadas = 0;

        return;
    }

    actualizarHistorial();

    // Esperar hasta tener las tres mediciones
    if (muestrasGuardadas < K_HISTORY) {

        Serial.print("Construyendo historial: ");
        Serial.print(muestrasGuardadas);
        Serial.println("/3");

        return;
    }

    digitalWrite(LED_PROCESS, HIGH);
    procesando = true;
    tiempoLED_Process = millis();

    // Construir las 12 entradas
    float in[N_IN];

    construirEntradas(in);

    // Ejecutar la red neuronal
    float p = nn_predict(in);

    controlarRelevador(p);
    mostrarDatos(p);
    enviarDatos(p);
}

//Leer SDS
bool leerSDS011() {
    static uint8_t datos[10];
    static int indice = 0;

    bool lecturaValida = false;

    while (sdsSerial.available() > 0) {

        uint8_t dato = sdsSerial.read();

        if (indice == 0 && dato != 0xAA)
            continue;

        if (indice == 1 && dato != 0xC0) {
            indice = 0;
            continue;
        }

        datos[indice] = dato;
        indice++;

        if (indice == 10) {
            indice = 0;

            if (datos[9] != 0xAB)
                continue;

            uint8_t checksum = 0;

            for (int i = 2; i <= 7; i++) {
                checksum += datos[i];
            }

            if (checksum != datos[8])
                continue;

            pm25 = (datos[2] + datos[3] * 256) / 10.0;
            pm10 = (datos[4] + datos[5] * 256) / 10.0;

            lecturaValida = true;
        }
    }

    return lecturaValida;
}

void setup() {
    Serial.begin(115200);

    // Configurar LEDs
    pinMode(LED_ESP32, OUTPUT);
    pinMode(LED_WIFI, OUTPUT);
    pinMode(LED_CCS811, OUTPUT);
    pinMode(LED_SDS011, OUTPUT);
    pinMode(LED_PROCESS, OUTPUT);
    pinMode(LED_ALERT, OUTPUT);
    pinMode(LED_SERVER, OUTPUT);

    digitalWrite(LED_SERVER, LOW);

    // Configurar relevador
    pinMode(relePin, OUTPUT);
    digitalWrite(relePin, HIGH);

    // Prueba de LEDs
    digitalWrite(LED_ESP32, HIGH);
    digitalWrite(LED_WIFI, HIGH);
    digitalWrite(LED_CCS811, HIGH);
    digitalWrite(LED_SDS011, HIGH);
    digitalWrite(LED_PROCESS, HIGH);
    digitalWrite(LED_ALERT, HIGH);
    digitalWrite(LED_SERVER, HIGH);

    delay(1000);

    digitalWrite(LED_ESP32, LOW);
    digitalWrite(LED_WIFI, LOW);
    digitalWrite(LED_CCS811, LOW);
    digitalWrite(LED_SDS011, LOW);
    digitalWrite(LED_PROCESS, LOW);
    digitalWrite(LED_ALERT, LOW);
    digitalWrite(LED_SERVER, LOW);

    Serial.println("Iniciando sistema AirQuality...");

    // Iniciar I2C
    Wire.begin(SDA_PIN, SCL_PIN);

    // Iniciar UART2
    sdsSerial.begin(
        9600,
        SERIAL_8N1,
        SDS_RX,
        SDS_TX
    );

    // Inicializar CCS811
    ccsInicializado = ccs.begin();

    if (ccsInicializado) {

        ccs.setDriveMode(CCS811_DRIVE_MODE_1SEC);

        Serial.println("CCS811 inicializado");

    } else {

        Serial.println("Error al iniciar CCS811");
    }

    // Iniciar WiFi
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);

    ultimoIntentoWiFi = millis();

    Serial.println("Conectando a WiFi...");

    Serial.println("UART2 inicializado");
    Serial.println("Sistema iniciado");
}

//LOOP
void loop() {
    gestionarWiFi();
    leerSensores();
    procesarDatos();
    actualizarLEDs();
}