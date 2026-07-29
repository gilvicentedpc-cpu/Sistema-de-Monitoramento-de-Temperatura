#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h> // Necessário para HTTPS / TLS 1.2+

// Configurações do OLED
Adafruit_SSD1306 display(128, 64, &Wire, -1);

// Configurações do Sensor
OneWire oneWire(4);
DallasTemperature sensores(&oneWire);

// Configurações de Rede Virtual do Wokwi
const char* ssid = "Wokwi-GUEST";
const char* password = "";

// Configurações do Projeto Industrial
const char* serverUrl = "https://httpbin.org"; // Servidor público de teste HTTPS
const char* deviceId = "ESP32-WROOM-32D-IND-01";    // ID único do dispositivo
const char* authToken = "Bearer SEU_TOKEN_JWT_OU_API_KEY_AQUI"; // Autenticação

// Variáveis de Controle de Tempo (Sem bloquear o processador com delay)
unsigned long últimoEnvio = 0;
const unsigned long intervaloEnvio = 60000; // 60 segundos (padrão solicitado)

// Variáveis para o Backoff Exponencial
int falhasConexao = 0;
unsigned long tempoEsperaWiFi = 1000; // Tempo inicial de 1 segundo

void conectarWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    falhasConexao = 0; // Reseta contador de falhas se conectou
    tempoEsperaWiFi = 1000;
    return;
  }

  Serial.println("\n[WIFI] Tentando conectar...");
  WiFi.begin(ssid, password);
  
  // Tenta conectar, se falhar aplica o Backoff Exponencial
  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 5000) {
    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() != WL_CONNECTED) {
    falhasConexao++;
    // Dobra o tempo de espera a cada falha (Backoff Exponencial) até o limite de 60s
    tempoEsperaWiFi = min((unsigned long)(1000 * pow(2, falhasConexao)), (unsigned long)60000);
    
    Serial.print("\n[WIFI] Falha na conexao. Proxima tentativa em: ");
    Serial.print(tempoEsperaWiFi / 1000);
    Serial.println(" segundos.");
    
    delay(tempoEsperaWiFi); // Aplica a pausa do backoff
  } else {
    Serial.println("\n[WIFI] Conectado com sucesso!");
    falhasConexao = 0;
    tempoEsperaWiFi = 1000;
  }
}

void setup() {
  Serial.begin(115200);
  
  // Inicialização do hardware
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.clearDisplay();
  display.setTextColor(WHITE);
  
  sensores.begin();
  
  conectarWiFi();
}

void loop() {
  // Garante a reconexão automática e resiliente do WiFi
  if (WiFi.status() != WL_CONNECTED) {
    conectarWiFi();
  }

  // Executa a leitura da temperatura de forma contínua
  sensores.requestTemperatures(); 
  float tempC = sensores.getTempCByIndex(0);
  
  // Atualiza display local de forma rápida (sem travar nos 60s de envio)
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("ID: "); display.println(deviceId);
  display.print("WiFi: "); display.println(WiFi.status() == WL_CONNECTED ? "OK" : "ERRO");
  
  display.setTextSize(2);
  display.setCursor(0, 30);
  display.print("TEMP: ");
  display.print(tempC, 1);
  display.print("C");
  display.display();

  // Rotina de envio HTTP POST a cada 60 segundos
  if (millis() - últimoEnvio >= intervaloEnvio) {
    últimoEnvio = millis();

    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\n[HTTPS] Preparando disparo de dados...");
      
      WiFiClientSecure cliente;
      // No Wokwi virtual, ignoramos a checagem estrita do certificado raiz do SSL/TLS
      // Na prática real, você carregaria o certificado CA aqui para TLS 1.2+ seguro.
      cliente.setInsecure(); 

      HTTPClient https;
      
      if (https.begin(cliente, serverUrl)) {
        // Configura Cabeçalhos Industriais (Headers)
        https.addHeader("Content-Type", "application/json");
        https.addHeader("Authorization", authToken);
        
        // Simulação do Timestamp (Em produção real você usaria a biblioteca NTPClient para hora exata)
        unsigned long timestampSimulado = millis() / 1000; 

        // Criação manual do Payload JSON estruturado conforme solicitado
        String jsonPayload = "{";
        jsonPayload += "\"device_id\":\"" + String(deviceId) + "\",";
        jsonPayload += "\"temperatura\":" + String(tempC, 2) + ",";
        jsonPayload += "\"timestamp\":" + String(timestampSimulado);
        jsonPayload += "}";

        Serial.print("[HTTPS] Enviando Payload: ");
        Serial.println(jsonPayload);

        // Dispara o método HTTP POST
        int httpCode = https.POST(jsonPayload);

        if (httpCode > 0) {
          Serial.print("[HTTPS] Código de Resposta do Servidor: ");
          Serial.println(httpCode);
          
          // Printa a resposta bruta do servidor no monitor serial para debug
          String payloadResposta = https.getString();
          Serial.println("[HTTPS] Resposta do Servidor:");
          Serial.println(payloadResposta);
        } else {
          Serial.print("[HTTPS] Falha no POST. Erro: ");
          Serial.println(https.errorToString(httpCode).c_str());
        }
        https.end();
      }
    }
  }
  
  delay(100); // Pequena pausa para estabilidade do loop principal
}
