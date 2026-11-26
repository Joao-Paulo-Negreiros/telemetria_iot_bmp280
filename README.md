# 📡 Telemetria IoT para monitoramento ambiental — UFC Campus Russas

Estação de monitoramento ambiental de baixo custo, baseada em **ESP32**, que mede temperatura, umidade, pressão e qualidade do ar em salas do campus. Cada leitura é gravada num **cartão microSD** e enviada por **HTTPS** para uma **API REST em Java/Spring Boot**, que persiste os dados no **PostgreSQL (Supabase)** e mantém uma cópia no **Google Sheets**.

Projeto desenvolvido na **Bolsa de Iniciação Acadêmica (BIA/PRAE) da UFC Campus Russas**, sob orientação do Prof. Me. Luiz Carlos Magalhães Olímpio (LAREB/UFC Russas), como fonte de dados para o projeto **FM-BIM** (modelagem informatizada em apoio à gestão sustentável do campus).

> Apresentado nos **XI Encontros Universitários da UFC Russas** (trilha IDTI, 2026), com resumo aprovado com nota 9,0 e apresentação oral avaliada com média 9,5.

---

## 🏗️ Arquitetura

```mermaid
flowchart LR
    subgraph Estacao["Estação (ESP32)"]
        S1[BMP280<br/>temp. + pressão]
        S2[AHT10<br/>temp. + umidade]
        S3[AHT30 + ENS160<br/>temp., umidade, eCO₂, TVOC]
        ESP[ESP32<br/>Deep Sleep 2 min]
        SD[(microSD<br/>/dados.csv)]
        S1 & S3 -- I²C principal --> ESP
        S2 -- I²C secundário --> ESP
        ESP -- SPI --> SD
    end

    ESP -- "Wi-Fi · HTTPS POST (JSON)" --> API

    subgraph Nuvem
        API[API REST<br/>Java 21 · Spring Boot<br/>Render]
        DB[(PostgreSQL<br/>Supabase)]
        GS[Google Apps Script<br/>→ Google Sheets]
        API --> DB
        API -. "@Async" .-> GS
    end
```

**Ciclo de funcionamento** (todo dentro do `setup()`, com `loop()` vazio):

1. O ESP32 acorda do Deep Sleep e conecta ao Wi-Fi (timeout de 15 s).
2. Lê os quatro sensores.
3. Grava uma linha no `/dados.csv` do microSD **antes** de tentar o envio.
4. Envia um único JSON por HTTPS para a API (timeout de 60 s).
5. Desliga o Wi-Fi e volta a dormir por 120 s.

A API salva a leitura no PostgreSQL, responde ao ESP32 e encaminha a cópia para o Google Sheets de forma assíncrona (`@Async`), para que o ESP32 não fique esperando o Google responder.

---

## 🔌 Hardware e pinagem

| Componente | Função | Interface | Pinos (ESP32) |
|---|---|---|---|
| BMP280 (0x76) | Temperatura e pressão | I²C principal (`Wire`) | SDA 21 · SCL 22 |
| Módulo AHT30 + ENS160 (0x53/0x52) | Temperatura, umidade, eCO₂ e TVOC | I²C principal (`Wire`) | SDA 21 · SCL 22 |
| AHT10 | Temperatura e umidade | I²C secundário (`TwoWire(1)`) | SDA 16 · SCL 17 |
| Módulo microSD | Registro local | SPI | CS 4 · SCK 18 · MISO 19 · MOSI 23 |

O AHT10 fica num **barramento I²C separado** porque usa o mesmo endereço do AHT30 (0x38). Os dois controladores I²C do ESP32 resolvem o conflito sem multiplexador.

Bibliotecas: `Adafruit_BMP280`, `Adafruit_AHTX0`, `ScioSense_ENS16x`, `SD`, `WiFiClientSecure`, `HTTPClient`.

---

## 🌐 API (Spring Boot)

Base: `/api/sensor`

| Método | Rota | Descrição |
|---|---|---|
| `POST` | `/validacao` | Recebe as leituras da estação (fluxo usado na campanha de novembro/2026) |
| `GET` | `/validacao/dados` | Lista as leituras de validação |
| `GET` | `/validacao/csv` | Exporta as leituras de validação em CSV |
| `POST` | `/enviar` | Recebe leituras do fluxo histórico |
| `GET` | `/dados` · `/csv` | Lista / exporta o fluxo histórico |
| `DELETE` | `/limpar` | Apaga o fluxo histórico. **Exige o cabeçalho `X-Admin-Token`**, e fica desativada se o token não estiver configurado |

Exemplo de payload enviado pelo ESP32:

```json
{
  "temperaturaBmp": 27.41,
  "pressao": 1008.62,
  "temperaturaAht": 25.18,
  "umidade": 58.3,
  "temperaturaAht30": 29.35,
  "umidadeAht30": 49.7,
  "eco2": 412,
  "tvoc": 9
}
```

A data e a hora são atribuídas pelo backend, no fuso `America/Fortaleza`.

---

## 📊 Validação experimental

A estação foi comparada com um datalogger comercial **TZ-TempU03** (exatidão de ±0,5 °C, segundo o fabricante) em dois ambientes do campus:

| Etapa | Período | Ambiente | Dados |
|---|---|---|---|
| 1 | 25/09 – 05/10/2026 | Operação contínua, ciclo de 5 min | 2.228 leituras válidas (sem referência) |
| 2 | 13 – 14/10/2026 | Sala isolada, sem climatização | 126 pares com o datalogger |
| 3 | 09 – 13/11/2026 | Laboratório LAREB, climatizado | ~97 h contínuas, ciclo de 2 min, 2.555 registros na nuvem |

**Principais resultados**

- **Registro local:** na etapa 3, 92,9% das 2.749 leituras gravadas no microSD tinham correspondência na nuvem, e 100% dos registros da nuvem estavam no cartão. O microSD preservou as 194 leituras ausentes no registro remoto; a maior lacuna foi de 10 leituras seguidas, cerca de 26 min.
- **Diagnóstico dos sensores de temperatura**, como desvio médio em relação ao datalogger (out. → nov.):
  - **AHT10:** −0,19 → +0,39 °C. Dentro da exatidão da referência, sem necessidade de correção.
  - **BMP280:** +1,06 → +2,47 °C. Desvio instável, por isso não é usado para temperatura.
  - **AHT30:** +4,03 → +4,12 °C. Desvio alto, mas estável, provavelmente causado pelo aquecimento do ENS160 no mesmo módulo.
- **Correção proposta para o AHT30:** subtrair 4,1 °C. O erro médio absoluto caiu de 4,03 para **0,24 °C** (out.) e de 4,12 para **0,49 °C** (nov.). No teste cruzado, com o desvio de uma campanha aplicado à outra, o erro ficou praticamente igual (0,23 e 0,51 °C).

> eCO₂ e TVOC são **estimativas** do ENS160 e não foram validados contra instrumento de referência.

---

## ⚙️ Como configurar

### Firmware (Arduino IDE)

1. Instale as bibliotecas listadas acima.
2. Copie `firmware/bmp_aht10/secrets.h.example` para `secrets.h`, na mesma pasta, e preencha:

   ```cpp
   #define WIFI_SSID     "NOME_DA_SUA_REDE"
   #define WIFI_PASSWORD "SENHA_DA_SUA_REDE"
   #define SERVER_URL    "https://SEU-BACKEND.onrender.com/api/sensor/validacao"
   ```

3. Grave `firmware/bmp_aht10/bmp_aht10.ino` no ESP32. O intervalo de coleta fica em `TEMPO_SONO_SEGUNDOS`.

### Backend

Localmente, copie `backend/src/main/resources/application.properties.example` para `application.properties` e preencha os valores. Em produção (Render, via `Dockerfile`), use variáveis de ambiente:

| Variável | Uso |
|---|---|
| `SPRING_DATASOURCE_URL` | URL JDBC do pooler do Supabase |
| `SPRING_DATASOURCE_USERNAME` · `SPRING_DATASOURCE_PASSWORD` | Credenciais do banco |
| `GOOGLE_SCRIPT_URL` | URL de implantação do Google Apps Script |
| `APP_ADMIN_TOKEN` | Token para a rota `DELETE /limpar` (opcional) |

```bash
cd backend
./mvnw spring-boot:run
```

`secrets.h` e `application.properties` estão no `.gitignore` e nunca devem ser versionados.

---

## 📁 Estrutura do repositório

```
firmware/
  bmp_aht10/          → firmware da estação (BMP280 + AHT10 + AHT30 + ENS160 + microSD)
backend/              → API Spring Boot (Java 21, Maven, Dockerfile para o Render)
google-sheets/        → Google Apps Script que recebe os dados na planilha
docs/relatorios/      → relatório técnico de funcionamento
```

---

## 🚧 Limitações e próximos passos

- **Reenvio automático:** hoje o microSD é um registro local, não uma fila. As leituras que falham no envio não são reenviadas.
- **Timestamp local:** o CSV do cartão não tem data e hora absolutas (falta RTC ou NTP).
- **TLS:** o ESP32 usa `setInsecure()`, então a conexão é cifrada, mas o certificado do servidor não é validado.
- **Abrigo ventilado** separando o ENS160 e o ESP32 dos sensores de temperatura.
- **Medição em três alturas**, como recomenda a ASHRAE 55 para conforto térmico (0,1 m, 1,1 m e 1,7 m).
- **Aplicar a correção do AHT30 no firmware**, depois de validá-la em mais ambientes e épocas do ano.
- **Integração com o modelo BIM** do campus via Dynamo/Revit, no projeto FM-BIM.

---

## 👤 Autor

**João Paulo Negreiros**, graduando em Engenharia de Software e bolsista BIA, UFC Campus Russas

Orientador: Prof. Me. Luiz Carlos Magalhães Olímpio, Laboratório de Reabilitação e Durabilidade das Construções (LAREB), UFC Campus Russas
