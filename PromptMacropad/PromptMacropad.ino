/***************************************************
Copyright (c) 2026 Luis Llamas
(www.luisllamas.es)

Prompt Macropad: a wireless pad of prompts for your AI assistant. Press one on an
M5Stack Core2, an M5Paper or an M5StickC Plus and the PC bridge (pc/MacropadBridge)
types it where your cursor is. Enter is never pressed.

The prompt travels over WiFi and MQTT; the bridge acknowledges it and reports the
typing progress in its state, published every 250 ms. See docs/protocol.md.

Licensed under the MIT License. See LICENSE.
****************************************************/

#include <M5Unified.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "Config.h"
#include "MacroPad.h"
#include "PadView.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy secrets.example.h to secrets.h and fill in your WiFi and MQTT settings"
#endif

static_assert(PromptCount <= PadView::MaxButtons, "Too many prompts for the screen.");

WiFiClient wifi;
PubSubClient mqtt(wifi);

// The MQTT link, as MacroPad sees it
class MqttLink {
public:
    void begin() {
        // A new ID on every boot: the bridge never confuses our seq 1 with the one of a previous run.
        snprintf(boot_, sizeof(boot_), "%08lx", (unsigned long)esp_random());
    }

    bool online() const {
        return haveHeartbeat_ && WiFi.status() == WL_CONNECTED && mqtt.connected() &&
               uint32_t(millis() - lastHeartbeatMs_) < Config::HeartbeatTimeoutMs;
    }
    bool busy() const { return busy_; }

    bool send(uint32_t seq, const Prompt& prompt) {
#if ARDUINOJSON_VERSION_MAJOR >= 7
        JsonDocument doc;
#else
        DynamicJsonDocument doc(256);
#endif
        doc["v"] = 1;
        doc["device"] = MACROPAD_DEVICE;
        doc["boot"] = (const char*)boot_;
        doc["seq"] = seq;
        doc["label"] = prompt.label;
        doc["text"] = prompt.text;
        static char packet[PacketSize];
        const size_t length = serializeJson(doc, packet, sizeof(packet));
        if (length == 0 || length >= sizeof(packet) - 1) return false;
        return mqtt.publish(PROMPT_TOPIC, (const uint8_t*)packet, length, false);
    }

    Ack ack(uint32_t seq, uint32_t& typed, uint32_t& total) const {
        if (seq != ackSeq_ || strcmp(ackBoot_, boot_) != 0) return Ack::None;
        typed = ackTyped_;
        total = ackTotal_;
        return ackResult_;
    }

    void forget() { haveHeartbeat_ = busy_ = false; }

    // State message from the bridge (see docs/protocol.md)
    void receive(const uint8_t* payload, unsigned int length) {
        if (length > 512) return;
#if ARDUINOJSON_VERSION_MAJOR >= 7
        JsonDocument doc;
#else
        DynamicJsonDocument doc(768);
#endif
        if (deserializeJson(doc, payload, length) || !doc.is<JsonObject>() || doc["v"] != 1) return;
        if (!doc["online"].is<bool>()) return;
        if (!doc["online"].as<bool>()) { forget(); return; }
        if (strcmp(doc["device"] | "", MACROPAD_DEVICE) != 0 || !doc["state"].is<const char*>()) return;

        lastHeartbeatMs_ = millis();
        haveHeartbeat_ = true;
        busy_ = strcmp(doc["state"].as<const char*>(), "typing") == 0;

        JsonObjectConst ack = doc["ack"].as<JsonObjectConst>();
        if (ack.isNull()) return;
        const char* result = ack["result"] | "";
        ackResult_ = strcmp(result, "typing") == 0 ? Ack::Typing
                   : strcmp(result, "typed") == 0 ? Ack::Typed
                   : strcmp(result, "rejected") == 0 ? Ack::Rejected
                   : strcmp(result, "cancelled") == 0 ? Ack::Cancelled : Ack::None;
        strncpy(ackBoot_, ack["boot"] | "", sizeof(ackBoot_) - 1);
        ackBoot_[sizeof(ackBoot_) - 1] = 0;
        ackSeq_ = ack["seq"] | 0u;
        ackTyped_ = ack["typed"] | 0u;
        ackTotal_ = ack["total"] | 0u;
    }

    static constexpr size_t PacketSize = 2 * MaxPromptBytes + 256;

private:
    char boot_[9] = "";
    bool haveHeartbeat_ = false, busy_ = false;
    uint32_t lastHeartbeatMs_ = 0;
    char ackBoot_[9] = "";
    uint32_t ackSeq_ = 0, ackTyped_ = 0, ackTotal_ = 0;
    Ack ackResult_ = Ack::None;
};

MqttLink Link;
MacroPad<MqttLink, PromptCount> Pad(Link, Prompts, Config::DebounceMs,
                                    Config::ConnectDelayMs, Config::AckTimeoutMs);
PadView View;
char clientId[40];
uint32_t lastAttemptMs = 0;
bool attempted = false;

void Receive(char*, uint8_t* payload, unsigned int length) { Link.receive(payload, length); }

LinkState CurrentLink() {
    if (WiFi.status() != WL_CONNECTED) return LinkState::NoWifi;
    if (!mqtt.connected()) return LinkState::NoBroker;
    return Link.online() ? LinkState::Online : LinkState::NoBridge;
}

// Status changes on the serial console. The prompt text itself is never printed.
void LogStatus(PadStatus status) {
    static PadStatus previous = PadStatus::Offline;
    if (status == previous) return;
    previous = status;
    const int active = Pad.activePrompt();
    const char* label = active >= 0 ? Prompts[active].label : "";
    switch (status) {
        case PadStatus::Sending: Serial.printf("Sending: %s\n", label); break;
        case PadStatus::Typing: Serial.printf("Typing on the PC: %s\n", label); break;
        case PadStatus::Ready: Serial.println("Ready"); break;
        case PadStatus::InvalidPrompt: Serial.println("Invalid prompt: 1..2048 bytes of UTF-8, no control characters"); break;
        case PadStatus::SendFailed: Serial.println("MQTT publish failed"); break;
        case PadStatus::NoAnswer: Serial.println("The bridge did not acknowledge the prompt"); break;
        case PadStatus::Rejected: Serial.println("The bridge refused the prompt (see its console)"); break;
        case PadStatus::Cancelled: Serial.println("The bridge stopped typing (the focus changed)"); break;
        default: Serial.println("Waiting for WiFi, broker and bridge"); break;
    }
}

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);
    Serial.begin(115200);
    if (!M5.Display.isEPD()) M5.Display.setBrightness(Config::Brightness);
    View.begin(Prompts, PromptCount);
    View.update(Pad.status(), LinkState::NoWifi, -1, 0, 0);

    Link.begin();
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    snprintf(clientId, sizeof(clientId), "macropad-%s-%06lX", MACROPAD_DEVICE,
             (unsigned long)(ESP.getEfuseMac() & 0xFFFFFF));
    mqtt.setServer(MQTT_BROKER, MQTT_PORT);
    mqtt.setBufferSize(MqttLink::PacketSize + 64);
    mqtt.setSocketTimeout(1);
    mqtt.setCallback(Receive);
}

void loop() {
    M5.update();
    const uint32_t now = millis();
    if (WiFi.status() != WL_CONNECTED || !mqtt.connected()) {
        Link.forget();
        if (WiFi.status() == WL_CONNECTED && (!attempted || now - lastAttemptMs >= Config::MqttRetryMs)) {
            attempted = true;
            lastAttemptMs = now;
            if (mqtt.connect(clientId, MQTT_USERNAME, MQTT_PASSWORD) && !mqtt.subscribe(STATE_TOPIC, 0))
                mqtt.disconnect();
        }
    } else {
        mqtt.loop();
    }

    bool down[PromptCount];
    View.readInput(down, PromptCount);
    Pad.update(down, millis());  // connect may have blocked: read the clock again
    View.update(Pad.status(), CurrentLink(), Pad.activePrompt(), Pad.typed(), Pad.total());
    LogStatus(Pad.status());
    delay(2);
}
