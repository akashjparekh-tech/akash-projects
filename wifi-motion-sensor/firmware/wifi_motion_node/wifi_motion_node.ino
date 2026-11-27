/*
 * WiFi CSI motion node
 * ---------------------
 * Connects to your AP, pings the gateway to create a steady stream of inbound
 * frames, measures Channel State Information on each one, and reports a single
 * "how much did the channel just change" score over UDP at 20 Hz.
 *
 * Board:   any ESP32 (classic ESP32 / ESP32-S2 / S3 with CSI support)
 * Core:    Arduino-ESP32 2.0.x (IDF 4.4) is the best-tested. 3.x also works on
 *          classic ESP32. C6/C5 use a different CSI config struct - not covered.
 *
 * Flash one of these per sensing location. Give each a unique NODE_ID.
 */

#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_wifi.h>
#include "ping/ping_sock.h"
#include "lwip/inet.h"

// ---------------------------------------------------------------- config ---
static const char *WIFI_SSID = "YOUR_WIFI_NAME";
static const char *WIFI_PASS = "YOUR_WIFI_PASSWORD";

static const char *NODE_ID    = "n6";          // unique per node

// Leave SERVER_IP empty and the node finds the server by itself: it broadcasts
// a short hello on the LAN until the server answers, then talks to it directly.
// Nothing to look up, nothing to reserve on the router, and it re-finds the
// server on its own if that machine ever changes address.
// Set it to a literal address only if broadcast is blocked on your network.
static const char *SERVER_IP  = "";
static const uint16_t SERVER_PORT = 9999;
static const uint16_t LOCAL_PORT  = 9998;
static const uint32_t HELLO_MS    = 1000;   // while searching
static const uint32_t RECHECK_MS  = 30000;  // confirm the server is still there

static const uint32_t REPORT_MS   = 50;   // 20 Hz telemetry
static const uint32_t PING_MS     = 10;   // ~100 inbound frames/sec
// Channel "memory": roughly 1/alpha packets. At ~100 pkt/s, 0.005 is about a
// 2-second window -- long enough that a person walking past is measured as a
// deviation rather than being absorbed into the model. An earlier value of
// 0.03 gave only 0.33 s, which tracked the walker and cancelled most of the
// signal; walk-throughs read roughly a third of their true amplitude.
static const float    EMA_ALPHA   = 0.005f;

// Usable 802.11n LLTF subcarriers on ESP32. Edges are guard bands, 32 is DC.
static const int SC_LO = 6;
static const int SC_HI = 58;

// ----------------------------------------------------------------- state ---
static WiFiUDP udp;
static uint8_t apMac[6];
static bool    apMacKnown = false;

static float ema[64];
static bool  emaReady = false;

static volatile bool roamed = false;   // set when the mesh moves us to another point

static IPAddress serverAddr;
static bool      serverFound = false;
static uint32_t  lastHello = 0;

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static volatile double   accDev  = 0.0;   // summed per-packet deviation
static volatile uint32_t accN    = 0;     // packets in this interval
static volatile int32_t  accRssi = 0;
static uint32_t seq = 0;

// ------------------------------------------------------------ CSI handler ---
// Runs in the WiFi task. Keep it short: no allocation, no logging, no blocking.
static void IRAM_ATTR csi_cb(void *ctx, wifi_csi_info_t *info) {
  if (!info || !info->buf || info->len < 128) return;
  if (apMacKnown && memcmp(info->mac, apMac, 6) != 0) return;  // only our AP

  const int8_t *b = info->buf;
  float amp[64];
  float sum = 0.0f;
  int   n   = 0;

  // ESP32 packs CSI as int8 pairs: [imag, real] per subcarrier.
  for (int i = SC_LO; i <= SC_HI; i++) {
    if (i == 32) continue;                      // DC bin carries no data
    float im = (float)b[i * 2];
    float re = (float)b[i * 2 + 1];
    float a  = sqrtf(re * re + im * im);
    amp[i] = a;
    sum += a;
    n++;
  }
  if (n == 0 || sum <= 0.0f) return;

  // Normalise by the packet's own mean amplitude. This cancels the receiver's
  // automatic gain control, which otherwise swamps the signal we care about.
  const float mean = sum / n;
  float dev = 0.0f;

  for (int i = SC_LO; i <= SC_HI; i++) {
    if (i == 32) continue;
    float a = amp[i] / mean;
    if (!emaReady) ema[i] = a;
    dev += fabsf(a - ema[i]);
    ema[i] += EMA_ALPHA * (a - ema[i]);         // slow-moving "empty room" model
  }
  emaReady = true;
  dev /= n;

  portENTER_CRITICAL_ISR(&mux);
  accDev += dev;
  accN   += 1;
  accRssi = info->rx_ctrl.rssi;
  portEXIT_CRITICAL_ISR(&mux);
}

// ------------------------------------------------------------------ setup ---
static void startCsi() {
  wifi_csi_config_t cfg;
  memset(&cfg, 0, sizeof(cfg));
  cfg.lltf_en          = true;   // 64 legacy long-training subcarriers
  cfg.htltf_en         = false;
  cfg.stbc_htltf2_en   = false;
  cfg.ltf_merge_en     = true;
  cfg.channel_filter_en = false;
  cfg.manu_scale       = false;
  cfg.shift            = 0;

  ESP_ERROR_CHECK(esp_wifi_set_csi_config(&cfg));
  ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(&csi_cb, NULL));
  ESP_ERROR_CHECK(esp_wifi_set_csi(true));
}

static void startPing() {
  ip_addr_t target;
  IPAddress gw = WiFi.gatewayIP();
  char buf[20];
  snprintf(buf, sizeof(buf), "%u.%u.%u.%u", gw[0], gw[1], gw[2], gw[3]);
  ipaddr_aton(buf, &target);

  esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
  cfg.target_addr     = target;
  cfg.count           = ESP_PING_COUNT_INFINITE;
  cfg.interval_ms     = PING_MS;
  cfg.timeout_ms      = 200;
  cfg.task_stack_size = 4096;

  esp_ping_callbacks_t cbs = {};
  esp_ping_handle_t h;
  if (esp_ping_new_session(&cfg, &cbs, &h) == ESP_OK) esp_ping_start(h);
}

void setup() {
  Serial.begin(115200);
  delay(200);

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);                 // power save would gap the packet stream
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("connecting");
  while (WiFi.status() != WL_CONNECTED) { delay(300); Serial.print("."); }
  Serial.printf("\nip %s  rssi %d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());

  memcpy(apMac, WiFi.BSSID(), 6);
  apMacKnown = true;

  udp.begin(LOCAL_PORT);
  if (strlen(SERVER_IP) > 0) {
    serverAddr.fromString(SERVER_IP);
    serverFound = true;
    Serial.printf("node %s using fixed server %s\n", NODE_ID, SERVER_IP);
  } else {
    Serial.printf("node %s searching for a server...\n", NODE_ID);
  }

  startCsi();
  startPing();
}

// --------------------------------------------------------------- discovery ---
// Broadcast a hello and listen for the server to identify itself. Costs one
// small packet per second while searching, then one every 30 s to notice if
// the server moves. Broadcast frames are expensive on WiFi, so we stop as soon
// as we have an answer.
static void findServer() {
  uint32_t now = millis();
  uint32_t gap = serverFound ? RECHECK_MS : HELLO_MS;
  if (now - lastHello >= gap) {
    lastHello = now;
    char hello[64];
    int n = snprintf(hello, sizeof(hello), "{\"hello\":1,\"id\":\"%s\"}", NODE_ID);
    IPAddress bcast = WiFi.localIP();
    bcast[3] = 255;                       // subnet broadcast, not 255.255.255.255
    udp.beginPacket(bcast, SERVER_PORT);
    udp.write((const uint8_t *)hello, n);
    udp.endPacket();
  }

  int len = udp.parsePacket();
  if (len > 0) {
    char buf[64] = {0};
    udp.read(buf, sizeof(buf) - 1);
    if (strstr(buf, "motion-server")) {
      IPAddress from = udp.remoteIP();
      if (!serverFound || from != serverAddr) {
        serverAddr = from;
        serverFound = true;
        Serial.printf("server found at %s\n", serverAddr.toString().c_str());
      }
    }
  }
}

// ------------------------------------------------------------------- loop ---
void loop() {
  if (strlen(SERVER_IP) == 0) findServer();

  static uint32_t next = 0;
  uint32_t now = millis();
  if ((int32_t)(now - next) < 0) { delay(2); return; }
  next = now + REPORT_MS;

  if (!serverFound) return;              // nothing to report to yet

  // Mesh systems (Google/Nest Wifi, eero, Deco) steer clients between points
  // without warning. A new point means a new BSSID, possibly a new channel, and
  // a completely different radio path -- so the old baseline is worthless.
  // Detect it, retrain the channel model, and tell the server to recalibrate.
  const uint8_t *bssid = WiFi.BSSID();
  if (bssid && memcmp(bssid, apMac, 6) != 0) {
    memcpy(apMac, bssid, 6);
    emaReady = false;
    roamed = true;
    Serial.printf("roamed to %02X:%02X:%02X:%02X:%02X:%02X ch=%d\n",
                  apMac[0], apMac[1], apMac[2], apMac[3], apMac[4], apMac[5],
                  WiFi.channel());
  }

  double  dev;
  uint32_t n;
  int32_t  rssi;
  portENTER_CRITICAL(&mux);
  dev = accDev; n = accN; rssi = accRssi;
  accDev = 0; accN = 0;
  portEXIT_CRITICAL(&mux);

  // score < 0 means "no packets arrived", which the server shows as a dropout
  float score = (n > 0) ? (float)(dev / n) : -1.0f;

  char msg[200];
  int len = snprintf(msg, sizeof(msg),
    "{\"id\":\"%s\",\"seq\":%lu,\"score\":%.6f,\"pkts\":%lu,\"rssi\":%ld,"
    "\"roam\":%d,\"ap\":\"%02X%02X\"}",
    NODE_ID, (unsigned long)seq++, score, (unsigned long)n, (long)rssi,
    roamed ? 1 : 0, apMac[4], apMac[5]);
  roamed = false;

  udp.beginPacket(serverAddr, SERVER_PORT);
  udp.write((const uint8_t *)msg, len);
  udp.endPacket();

  if (WiFi.status() != WL_CONNECTED) ESP.restart();
}
