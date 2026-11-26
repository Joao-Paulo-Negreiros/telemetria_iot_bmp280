/*
 * ============================================================
 * TELEMETRIA BIA — FIRMWARE ESP32
 * ============================================================
 *
 * Sensores:
 *   - BMP280
 *   - AHT10
 *   - AHT30
 *   - ENS160
 *
 * Outros:
 *   - MicroSD
 *   - Wi-Fi
 *   - Deep Sleep
 *
 * Arquitetura I2C:
 *   - I2C principal: Wire
 *       SDA = GPIO 21
 *       SCL = GPIO 22
 *
 *   - I2C secundário: I2C_Secundario
 *       SDA = GPIO 16
 *       SCL = GPIO 17
 *
 * MicroSD:
 *   - CS   = GPIO 4
 *   - SCK  = GPIO 18
 *   - MISO = GPIO 19
 *   - MOSI = GPIO 23
 *
 * ENS160:
 *   - Biblioteca: ScioSense_ENS16x
 *   - Endereço: 0x53
 *
 * Deep Sleep:
 *   - 120 segundos (campanha de novembro de 2026)
 *
 * Data: 25/09/2026
 * ============================================================
 */

// ============================================================
// BIBLIOTECAS
// ============================================================

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#include <Wire.h>

#include <Adafruit_BMP280.h>
#include <Adafruit_AHTX0.h>

#include <ScioSense_ENS16x.h>

#include <SPI.h>
#include <SD.h>

#include "esp_sleep.h"
#include "secrets.h"

// ============================================================
// CONFIGURAÇÕES GERAIS
// ============================================================

#define TEMPO_SONO_SEGUNDOS 120
#define US_PARA_S 1000000ULL

// ============================================================
// I2C SECUNDÁRIO
// ============================================================

#define I2C_SEC_SDA 16
#define I2C_SEC_SCL 17

// ============================================================
// ENDEREÇOS DO ENS160
// ============================================================

#define ENS160_ENDERECO_PRINCIPAL 0x53
#define ENS160_ENDERECO_ALTERNATIVO 0x52

// ============================================================
// CONTADOR DE CICLOS
// ============================================================

RTC_DATA_ATTR int contadorCiclos = 0;

// ============================================================
// CONFIGURAÇÃO DE REDE
// ============================================================

const char* ssid = WIFI_SSID;
const char* password = WIFI_PASSWORD;
const char* serverUrl = SERVER_URL;

// ============================================================
// OBJETOS I2C
// ============================================================

// I2C secundário
TwoWire I2C_Secundario = TwoWire(1);

// ============================================================
// OBJETOS DOS SENSORES
// ============================================================

// BMP280 -> I2C principal
Adafruit_BMP280 bmp;

// AHT30 -> I2C principal
Adafruit_AHTX0 aht30;

// ENS160 -> I2C principal
ENS160 ens160;

// AHT10 -> I2C secundário
Adafruit_AHTX0 aht10;

// ============================================================
// MICROSD
// ============================================================

const int SD_CS_PIN = 4;
const char* LOG_FILE = "/dados.csv";

bool sdDisponivel = false;

// ============================================================
// FUNÇÃO: MOSTRAR STATUS DO ENS160
// ============================================================

void mostrarStatusENS160() {

  Ens16x_DeviceStatus status =
    ens160.getDeviceStatus();

  // Os bits 3 e 2 representam o VALIDITY FLAG:
  //
  // 0 = operação normal
  // 1 = warm-up
  // 2 = initial start-up
  // 3 = saída inválida

  uint8_t validade =
    (status &
     (ENS16X_DEVICE_STATUS_VALID_HIGH |
      ENS16X_DEVICE_STATUS_VALID_LOW)) >> 2;

  Serial.println();
  Serial.println(
    "----- STATUS DO ENS160 -----"
  );

  // ----------------------------------------------------------
  // Status completo em binário
  // ----------------------------------------------------------

  Serial.print(
    "Device Status: 0b"
  );

  for (int bit = 7; bit >= 0; bit--) {

    Serial.print(
      (status >> bit) & 0x01
    );
  }

  Serial.println();

  // ----------------------------------------------------------
  // Validity Flag
  // ----------------------------------------------------------

  Serial.print(
    "Validity Flag: "
  );

  Serial.println(
    validade
  );

  switch (validade) {

    case 0:

      Serial.println(
        "Estado: OPERACAO NORMAL"
      );

      break;

    case 1:

      Serial.println(
        "Estado: WARM-UP"
      );

      break;

    case 2:

      Serial.println(
        "Estado: INITIAL START-UP"
      );

      break;

    case 3:

      Serial.println(
        "Estado: SAIDA INVALIDA"
      );

      break;

    default:

      Serial.println(
        "Estado: DESCONHECIDO"
      );

      break;
  }

  // ----------------------------------------------------------
  // Sensor ativo
  // ----------------------------------------------------------

  Serial.print(
    "Sensor ativo: "
  );

  if (
    status &
    ENS16X_DEVICE_STATUS_ACTIVE
  ) {

    Serial.println(
      "SIM"
    );

  } else {

    Serial.println(
      "NAO"
    );
  }

  // ----------------------------------------------------------
  // Erro
  // ----------------------------------------------------------

  Serial.print(
    "Erro no sensor: "
  );

  if (
    status &
    ENS16X_DEVICE_STATUS_ERROR
  ) {

    Serial.println(
      "SIM"
    );

  } else {

    Serial.println(
      "NAO"
    );
  }

  // ----------------------------------------------------------
  // Novo dado
  // ----------------------------------------------------------

  Serial.print(
    "Novo dado disponivel: "
  );

  if (
    status &
    ENS16X_DEVICE_STATUS_NEW_DATA
  ) {

    Serial.println(
      "SIM"
    );

  } else {

    Serial.println(
      "NAO"
    );
  }

  Serial.println(
    "----------------------------"
  );
}

// ============================================================
// FUNÇÃO: INICIALIZAR ENS160
// ============================================================
//
// IMPORTANTE:
//
// begin() configura a comunicação I2C.
//
// init() é necessário para inicializar o dispositivo,
// ler PART_ID / versão e validar o ENS160.
//
// Não substituímos init() por isConnected(), pois
// isConnected() depende das informações carregadas
// durante a inicialização.
// ============================================================

bool inicializarENS160() {

  Serial.println();

  Serial.println(
    "Inicializando ENS160 com biblioteca ScioSense_ENS16x..."
  );

  // ----------------------------------------------------------
  // Tenta endereço principal: 0x53
  // ----------------------------------------------------------

  Serial.println(
    "Tentando endereco 0x53..."
  );

  ens160.begin(
    &Wire,
    ENS160_ENDERECO_PRINCIPAL
  );

  delay(100);

  if (
    ens160.init()
  ) {

    Serial.println(
      "ENS160 detectado no endereco 0x53."
    );

    return true;
  }

  // ----------------------------------------------------------
  // Tenta endereço alternativo: 0x52
  // ----------------------------------------------------------

  Serial.println(
    "ENS160 nao respondeu em 0x53."
  );

  Serial.println(
    "Tentando endereco 0x52..."
  );

  ens160.begin(
    &Wire,
    ENS160_ENDERECO_ALTERNATIVO
  );

  delay(100);

  if (
    ens160.init()
  ) {

    Serial.println(
      "ENS160 detectado no endereco 0x52."
    );

    return true;
  }

  // ----------------------------------------------------------
  // Falha
  // ----------------------------------------------------------

  Serial.println(
    "ERRO: ENS160 nao foi inicializado."
  );

  return false;
}

// ============================================================
// FUNÇÃO: INICIALIZAR MICROSD
// ============================================================

bool inicializarSD() {

  Serial.println();

  Serial.println(
    "Inicializando cartao SD..."
  );

  // ----------------------------------------------------------
  // Configuração SPI
  // ----------------------------------------------------------

  SPI.begin(
    18,          // SCK
    19,          // MISO
    23,          // MOSI
    SD_CS_PIN    // CS
  );

  pinMode(
    SD_CS_PIN,
    OUTPUT
  );

  digitalWrite(
    SD_CS_PIN,
    HIGH
  );

  // ----------------------------------------------------------
  // Primeira tentativa: 20 MHz
  // ----------------------------------------------------------

  Serial.println(
    "Tentativa 1: SPI a 20 MHz..."
  );

  if (
    SD.begin(
      SD_CS_PIN,
      SPI,
      20000000
    )
  ) {

    Serial.println(
      "Cartao SD detectado com sucesso."
    );

    return true;
  }

  Serial.println(
    "Primeira tentativa falhou."
  );

  // ----------------------------------------------------------
  // Finaliza tentativa anterior
  // ----------------------------------------------------------

  SD.end();

  delay(100);

  // ----------------------------------------------------------
  // Segunda tentativa: 4 MHz
  // ----------------------------------------------------------

  Serial.println(
    "Tentativa 2: SPI a 4 MHz..."
  );

  if (
    SD.begin(
      SD_CS_PIN,
      SPI,
      4000000
    )
  ) {

    Serial.println(
      "Cartao SD detectado com SPI a 4 MHz."
    );

    return true;
  }

  // ----------------------------------------------------------
  // Falha definitiva
  // ----------------------------------------------------------

  Serial.println(
    "ERRO: Cartao SD nao foi detectado."
  );

  Serial.println(
    "Verifique alimentacao, CS, SCK, MISO, MOSI e cartao."
  );

  return false;
}

// ============================================================
// FUNÇÃO: GRAVAR LEITURA NO SD
// ============================================================

void logNoSD(
  float tempBMP,
  float pressao,
  float tempAHT10,
  float umidAHT10,
  float tempAHT30,
  float umidAHT30,
  int eco2,
  int tvoc
) {

  if (
    !sdDisponivel
  ) {

    return;
  }

  // ----------------------------------------------------------
  // Cria arquivo caso não exista
  // ----------------------------------------------------------

  if (
    !SD.exists(LOG_FILE)
  ) {

    Serial.println(
      "Arquivo dados.csv nao existe. Criando..."
    );

    File arquivoCabecalho =
      SD.open(
        LOG_FILE,
        FILE_WRITE
      );

    if (
      arquivoCabecalho
    ) {

      arquivoCabecalho.println(
        "ciclo;millis;tempBMP;pressao;"
        "tempAHT10;umidAHT10;"
        "tempAHT30;umidAHT30;"
        "eco2;tvoc"
      );

      arquivoCabecalho.close();

    } else {

      Serial.println(
        "Erro: nao foi possivel criar dados.csv."
      );

      return;
    }
  }

  // ----------------------------------------------------------
  // Abre arquivo para acrescentar dados
  // ----------------------------------------------------------

  File arquivo =
    SD.open(
      LOG_FILE,
      FILE_APPEND
    );

  if (
    !arquivo
  ) {

    Serial.println(
      "Erro: nao foi possivel abrir dados.csv para escrita."
    );

    return;
  }

  // ----------------------------------------------------------
  // Grava os dados
  // ----------------------------------------------------------

  arquivo.print(contadorCiclos);
  arquivo.print(";");

  arquivo.print(millis());
  arquivo.print(";");

  arquivo.print(tempBMP, 2);
  arquivo.print(";");

  arquivo.print(pressao, 2);
  arquivo.print(";");

  arquivo.print(tempAHT10, 2);
  arquivo.print(";");

  arquivo.print(umidAHT10, 2);
  arquivo.print(";");

  arquivo.print(tempAHT30, 2);
  arquivo.print(";");

  arquivo.print(umidAHT30, 2);
  arquivo.print(";");

  arquivo.print(eco2);
  arquivo.print(";");

  arquivo.println(tvoc);

  arquivo.close();

  Serial.println(
    "Leitura gravada no SD."
  );
}

// ============================================================
// FUNÇÃO: ENVIAR LEITURA ÚNICA
// ============================================================
//
// Cada ciclo gera apenas UM POST.
//

void enviarLeituraUnica(
  float tempBMP,
  float pressao,
  float tempAHT10,
  float umidAHT10,
  float tempAHT30,
  float umidAHT30,
  int eco2,
  int tvoc
) {

  // ----------------------------------------------------------
  // Backup local primeiro
  // ----------------------------------------------------------

  logNoSD(
    tempBMP,
    pressao,
    tempAHT10,
    umidAHT10,
    tempAHT30,
    umidAHT30,
    eco2,
    tvoc
  );

  // ----------------------------------------------------------
  // Verifica conexão Wi-Fi
  // ----------------------------------------------------------

  if (
    WiFi.status() != WL_CONNECTED
  ) {

    Serial.println(
      "Wi-Fi indisponivel. Leitura ficou apenas no SD."
    );

    return;
  }

  // ----------------------------------------------------------
  // Cliente HTTPS
  // ----------------------------------------------------------

  WiFiClientSecure client;

  // Mantido para o teste atual.
  // Futuramente pode ser substituído por certificado CA.

  client.setInsecure();

  HTTPClient http;

  http.setTimeout(
    60000
  );

  // ----------------------------------------------------------
  // Inicializa HTTP
  // ----------------------------------------------------------

  if (
    !http.begin(
      client,
      serverUrl
    )
  ) {

    Serial.println(
      "Erro ao iniciar conexao HTTPS."
    );

    return;
  }

  http.addHeader(
    "Content-Type",
    "application/json"
  );

  // ----------------------------------------------------------
  // Monta JSON
  // ----------------------------------------------------------

  String json = "{";

  json +=
    "\"temperaturaBmp\":" +
    String(
      tempBMP,
      2
    ) +
    ",";

  json +=
    "\"pressao\":" +
    String(
      pressao,
      2
    ) +
    ",";

  json +=
    "\"temperaturaAht\":" +
    String(
      tempAHT10,
      2
    ) +
    ",";

  json +=
    "\"umidade\":" +
    String(
      umidAHT10,
      2
    ) +
    ",";

  json +=
    "\"temperaturaAht30\":" +
    String(
      tempAHT30,
      2
    ) +
    ",";

  json +=
    "\"umidadeAht30\":" +
    String(
      umidAHT30,
      2
    ) +
    ",";

  json +=
    "\"eco2\":" +
    String(
      eco2
    ) +
    ",";

  json +=
    "\"tvoc\":" +
    String(
      tvoc
    );

  json += "}";

  // ----------------------------------------------------------
  // Exibe payload
  // ----------------------------------------------------------

  Serial.println();

  Serial.println(
    "====================================="
  );

  Serial.println(
    "Payload enviado:"
  );

  Serial.println(
    json
  );

  Serial.println(
    "====================================="
  );

  // ----------------------------------------------------------
  // POST
  // ----------------------------------------------------------

  int resposta =
    http.POST(
      json
    );

  Serial.print(
    "Payload Unico -> HTTPS Status: "
  );

  Serial.println(
    resposta
  );

  // ----------------------------------------------------------
  // Resposta do backend
  // ----------------------------------------------------------

  if (
    resposta > 0
  ) {

    String respostaServidor =
      http.getString();

    Serial.print(
      "Resposta da API: "
    );

    Serial.println(
      respostaServidor
    );

  } else {

    Serial.print(
      "Falha na requisicao. Erro: "
    );

    Serial.println(
      http.errorToString(
        resposta
      ).c_str()
    );
  }

  http.end();
}

// ============================================================
// SETUP
// ============================================================

void setup() {

  // ==========================================================
  // SERIAL
  // ==========================================================

  Serial.begin(
    115200
  );

  delay(200);

  // ==========================================================
  // CONTADOR
  // ==========================================================

  contadorCiclos++;

  Serial.println();

  Serial.println(
    "====================================="
  );

  Serial.print(
    "Ciclo numero: "
  );

  Serial.println(
    contadorCiclos
  );

  Serial.println(
    "====================================="
  );

  // ==========================================================
  // I2C PRINCIPAL
  // ==========================================================

  Serial.println(
    "Inicializando I2C principal..."
  );

  Wire.begin(
    21,
    22
  );

  // ==========================================================
  // I2C SECUNDÁRIO
  // ==========================================================

  Serial.println(
    "Inicializando I2C secundario..."
  );

  I2C_Secundario.begin(
    I2C_SEC_SDA,
    I2C_SEC_SCL
  );

  // ==========================================================
  // BMP280
  // ==========================================================

  Serial.println();

  Serial.println(
    "Inicializando BMP280..."
  );

  if (
    bmp.begin(0x76)
  ) {

    Serial.println(
      "Sensor BMP280 detectado com sucesso!"
    );

  } else {

    Serial.println(
      "ERRO: BMP280 nao detectado."
    );
  }

  // ==========================================================
  // AHT30
  // ==========================================================

  Serial.println();

  Serial.println(
    "Inicializando AHT30..."
  );

  if (
    aht30.begin(&Wire)
  ) {

    Serial.println(
      "Sensor AHT30 detectado com sucesso!"
    );

  } else {

    Serial.println(
      "ERRO: AHT30 nao detectado."
    );
  }

  // ==========================================================
  // ENS160
  // ==========================================================

  bool ens160Disponivel =
    inicializarENS160();

  if (
    ens160Disponivel
  ) {

    Serial.println();

    Serial.println(
      "Configurando ENS160 em modo Standard..."
    );

    Result resultadoModo =
      ens160.startStandardMeasure();

    if (
      resultadoModo == RESULT_OK
    ) {

      Serial.println(
        "ENS160 entrou em modo Standard."
      );

    } else {

      Serial.print(
        "ERRO ao iniciar modo Standard. Codigo: "
      );

      Serial.println(
        resultadoModo
      );
    }

  }

  // ==========================================================
  // AHT10
  // ==========================================================

  Serial.println();

  Serial.println(
    "Inicializando AHT10..."
  );

  if (
    aht10.begin(
      &I2C_Secundario
    )
  ) {

    Serial.println(
      "Sensor AHT10 detectado com sucesso!"
    );

  } else {

    Serial.println(
      "ERRO: AHT10 nao detectado."
    );
  }

  // ==========================================================
  // MICROSD
  // ==========================================================

  sdDisponivel =
    inicializarSD();

  // ==========================================================
  // WI-FI
  // ==========================================================

  Serial.println();

  Serial.println(
    "Conectando ao Wi-Fi..."
  );

  WiFi.begin(
    ssid,
    password
  );

  unsigned long inicioWiFi =
    millis();

  while (
    WiFi.status() != WL_CONNECTED &&
    millis() - inicioWiFi < 15000
  ) {

    delay(500);

    Serial.print(".");
  }

  Serial.println();

  if (
    WiFi.status() == WL_CONNECTED
  ) {

    Serial.println(
      "Conectado ao Wi-Fi!"
    );

    Serial.print(
      "IP local: "
    );

    Serial.println(
      WiFi.localIP()
    );

  } else {

    Serial.println(
      "Falha na conexao Wi-Fi."
    );
  }

  // ==========================================================
  // LEITURA DO BMP280
  // ==========================================================

  float tempBMP =
    bmp.readTemperature();

  float pressaoBMP =
    bmp.readPressure() / 100.0F;

  // ==========================================================
  // LEITURA DO AHT10
  // ==========================================================

  sensors_event_t hum10;
  sensors_event_t temp10;

  aht10.getEvent(
    &hum10,
    &temp10
  );

  float tempAHT10 =
    temp10.temperature;

  float umidAHT10 =
    hum10.relative_humidity;

  // ==========================================================
  // LEITURA DO AHT30
  // ==========================================================

  sensors_event_t hum30;
  sensors_event_t temp30;

  aht30.getEvent(
    &hum30,
    &temp30
  );

  float tempAHT30 =
    temp30.temperature;

  float umidAHT30 =
    hum30.relative_humidity;

  // ==========================================================
  // LEITURA DO ENS160
  // ==========================================================

  int eco2Val = 0;
  int tvocVal = 0;

  if (
    ens160Disponivel
  ) {

    Serial.println();

    Serial.println(
      "Aguardando nova leitura do ENS160..."
    );

    // Aguarda o tempo de resposta
    // especificado para o modo Standard.
    ens160.wait();

    // Atualiza os dados internos da biblioteca.
    Result resultadoENS =
      ens160.update();

    if (
      resultadoENS == RESULT_OK
    ) {

      Serial.println(
        "Leitura do ENS160 realizada com sucesso."
      );

      // ------------------------------------------------------
      // Mostra o status real do sensor
      // ------------------------------------------------------

      mostrarStatusENS160();

      // ------------------------------------------------------
      // Obtém eCO2 e TVOC
      // ------------------------------------------------------

      eco2Val =
        ens160.getEco2();

      tvocVal =
        ens160.getTvoc();

      Serial.print(
        "eCO2: "
      );

      Serial.print(
        eco2Val
      );

      Serial.println(
        " ppm"
      );

      Serial.print(
        "TVOC: "
      );

      Serial.print(
        tvocVal
      );

      Serial.println(
        " ppb"
      );

    } else {

      Serial.print(
        "Erro ao atualizar ENS160. Codigo: "
      );

      Serial.println(
        resultadoENS
      );

      // Mesmo em caso de erro,
      // mostramos o status disponível.
      mostrarStatusENS160();
    }

  } else {

    Serial.println();

    Serial.println(
      "ENS160 indisponivel."
    );

    Serial.println(
      "eCO2 e TVOC permanecerao em 0."
    );
  }

  // ==========================================================
  // ENVIO E BACKUP
  // ==========================================================

  enviarLeituraUnica(
    tempBMP,
    pressaoBMP,
    tempAHT10,
    umidAHT10,
    tempAHT30,
    umidAHT30,
    eco2Val,
    tvocVal
  );

  // ==========================================================
  // DESLIGA WI-FI
  // ==========================================================

  Serial.println();

  Serial.println(
    "Desligando Wi-Fi..."
  );

  WiFi.disconnect(
    true
  );

  WiFi.mode(
    WIFI_OFF
  );

  // ==========================================================
  // DEEP SLEEP
  // ==========================================================

  Serial.println();

  Serial.print(
    "Entrando em Deep Sleep por "
  );

  Serial.print(
    TEMPO_SONO_SEGUNDOS
  );

  Serial.println(
    " segundos..."
  );

  Serial.flush();

  esp_sleep_enable_timer_wakeup(
    TEMPO_SONO_SEGUNDOS *
    US_PARA_S
  );

  esp_deep_sleep_start();
}

// ============================================================
// LOOP
// ============================================================
//
// Não utilizado.
// O ciclo inteiro acontece no setup.
//

void loop() {
}