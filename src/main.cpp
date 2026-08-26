#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include "rfm69.h"
#include "config.h"

WiFiClientSecure espClient;
PubSubClient mqttclient(espClient);

struct cavi_message {
  uint32_t dev;
  uint32_t net;
  uint32_t dup_count;
  uint32_t rx_millis;
  uint8_t msg;
};

struct cavi_message last_msg;
char jsonStr[1024];
char topicStr[128];
int inChar;
char serialArray[64];
int serialArrayIndex = 0;

void publishStatus(const char *status) {
  if (!MQTT_DISABLED && mqttclient.connected()) {
    snprintf(jsonStr, sizeof(jsonStr), "{\"status\":\"%s\"}", status);
    mqttclient.publish(MQTT_STATUS_TOPIC, jsonStr);
  }
}

static void publishAllHADiscoveries() {
  if (!HA_DISCOVERY_ENABLED || !mqttclient.connected()) {
    return;
  }

  for (uint8_t i = 0; i < DEVICES_COUNT; i++) {
    const Device *device = &DEVICES[i];

    if (device->is_controller) {
      // Publish controller as command buttons
      char test_topic[512];
      // 1. TEST BUTTON
      snprintf(test_topic, sizeof(test_topic),
               "%s/button/cavius_test/config", HA_DISCOVERY_PREFIX);

      snprintf(jsonStr, sizeof(jsonStr),
               "{\"name\":\"Test\",\"command_topic\":\"%s\",\"payload_press\":\"test\","
               "\"unique_id\":\"cavius_test_cmd\",\"device\":{\""
               "identifiers\":[\"cavius_controller\"],\"name\":\"Cavius Virtual Alarm\",\"model\":\"ESP32 RFM69\"}}",
               MQTT_CMD_TOPIC);
      mqttclient.publish(test_topic, jsonStr, true);

      // 2. ALARM BUTTON
      char alarm_topic[512];
      snprintf(alarm_topic, sizeof(alarm_topic),
               "%s/button/cavius_alarm/config", HA_DISCOVERY_PREFIX); 

      snprintf(jsonStr, sizeof(jsonStr),
               "{\"name\":\"Alarm\",\"command_topic\":\"%s\",\"payload_press\":\"alarm\","
               "\"unique_id\":\"cavius_trigger_alarm_cmd\",\"device\":{\""
               "identifiers\":[\"cavius_controller\"],\"name\":\"Cavius Virtual Alarm\",\"model\":\"ESP32 RFM69\"}}",
               MQTT_CMD_TOPIC);
      mqttclient.publish(alarm_topic, jsonStr, true);

      // 3. MUTE BUTTON
      char mute_topic[512];
      snprintf(mute_topic, sizeof(mute_topic),
               "%s/button/cavius_mute/config", HA_DISCOVERY_PREFIX);

      snprintf(jsonStr, sizeof(jsonStr),
               "{\"name\":\"Mute\",\"command_topic\":\"%s\",\"payload_press\":\"mute\","
               "\"unique_id\":\"cavius_mute_alarm_cmd\",\"device\":{\""
               "identifiers\":[\"cavius_controller\"],\"name\":\"Cavius Virtual Alarm\",\"manufacturer\":\"DIY\",\"model\":\"ESP32 RFM69\"}}",
               MQTT_CMD_TOPIC);
      mqttclient.publish(mute_topic, jsonStr, true);

      Serial.println("Published HA Discovery for Controller");
    } else {
      char binary_discovery_topic[256];
      snprintf(binary_discovery_topic, sizeof(binary_discovery_topic),
               "%s/binary_sensor/cavius_%lu/config", HA_DISCOVERY_PREFIX, (unsigned long)device->id);

      char state_topic[256];
      snprintf(state_topic, sizeof(state_topic), "%s/%lu", MQTT_TOPIC, (unsigned long)device->id);

      // Publish the Discovery Config with name=null and has_entity_name=true
      snprintf(jsonStr, sizeof(jsonStr),
               "{\"name\":null,\"has_entity_name\":true,\"state_topic\":\"%s\",\"value_template\":\"{{ 'ON' if value_json.message == 'alarm' else 'OFF' }}\","
               "\"json_attributes_topic\":\"%s\",\"json_attributes_template\":\"{\\\"status\\\":\\\"{{ value_json.message }}\\\"}\","
               "\"payload_on\":\"ON\",\"payload_off\":\"OFF\",\"device_class\":\"smoke\","
               "\"unique_id\":\"cavius_alarm_%lu\",\"device\":{\""
               "identifiers\":[\"cavius_%lu\"],\"name\":\"%s\",\"manufacturer\":\"Cavius\",\"model\":\"Photoelectric/Optical smoke detection\"}}",
               state_topic, state_topic, (unsigned long)device->id, (unsigned long)device->id, device->name);
      
      mqttclient.publish(binary_discovery_topic, jsonStr, true);

      // Publish a default "clear" state so it doesn't show as "unknown"
      char default_payload[128];
      snprintf(default_payload, sizeof(default_payload), 
               "{\"device\":%lu,\"message\":\"clear\"}", (unsigned long)device->id);
               
      mqttclient.publish(state_topic, default_payload, true); 
      
      Serial.print("Published HA Discovery and initial state for ");
      Serial.println(device->name);
    }
  }
}

static void sendCaviGroupMessage(const char *action, uint32_t group, uint8_t code) {
  Serial.print("Sending ");
  Serial.print(action);
  Serial.print(" to ");
  Serial.print(group);
  Serial.println(" group");

  if (cavi_sendmsg(group, 8989, code) == 0) {
    Serial.println("Sent");
  } else {
    Serial.println("Send failed!");
  }
}

void sendCaviCommand(const char *cmd) {
  cavi_disable_rx();

  if (strcmp(cmd, "test") == 0) {
    sendCaviGroupMessage("test alarm", CAVI_GROUP, 0x40);
  } else if (strcmp(cmd, "alarm") == 0) {
    sendCaviGroupMessage("alarm", CAVI_GROUP, 0x20);
  } else if (strcmp(cmd, "mute") == 0) {
    sendCaviGroupMessage("mute", CAVI_GROUP, 0x04);
  } else {
    Serial.print("Unknown command: ");
    Serial.println(cmd);
  }

  cavi_enable_rx();
}

void mqtt_callback(char* topic, byte* payload, unsigned int length) {
  if (length >= sizeof(jsonStr)) {
    Serial.println("MQTT command too long");
    return;
  }

  char cmd[64];
  memcpy(cmd, payload, length);
  cmd[length] = '\0';

  Serial.print("MQTT command received: ");
  Serial.println(cmd);
  sendCaviCommand(cmd);
}

void connectWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("WiFi connecting to SSID ");
  Serial.println(WIFI_SSID);

  while (WiFi.status() != WL_CONNECTED) {
    delay(10);
  }

  Serial.print("WiFi connected! My IP is ");
  Serial.println(WiFi.localIP());
}

void setup() {
  Serial.begin(115200);

  if (!rfm69_setup()) {
    Serial.println("RFM69 setup failed");
    return;
  }

  if (!MQTT_DISABLED) {
    if (MQTT_USE_INSECURE) {
      espClient.setInsecure();
    }

    mqttclient.setServer(MQTT_HOST, MQTT_PORT);
    mqttclient.setCallback(mqtt_callback);
    mqttclient.setBufferSize(1024);
  }

  connectWiFi();
  cavi_enable_rx();
}

void loop() {
  int cavi_rx_rtn;
  struct cavi_message curr_msg;

  if (!MQTT_DISABLED) {
    if (!mqttclient.connected()) {
      Serial.println("Attempting MQTT connection...");
      if (mqttclient.connect(MQTT_CLIENT_ID, MQTT_USERNAME, MQTT_PASSWORD)) {
        Serial.println("MQTT connected");
        mqttclient.subscribe(MQTT_CMD_TOPIC);
        publishStatus("connected");
        publishAllHADiscoveries();
      } else {
        Serial.println("MQTT connection failed");
      }
    }

    mqttclient.loop();
  }

  cavi_rx_rtn = cavi_try_rxmsg(&curr_msg.net, &curr_msg.dev, &curr_msg.msg);
  if (cavi_rx_rtn > 0) {
    curr_msg.rx_millis = millis();
    bool same_message = curr_msg.net == last_msg.net && curr_msg.dev == last_msg.dev && curr_msg.msg == last_msg.msg;
    bool within_timeout = last_msg.rx_millis != 0 && (curr_msg.rx_millis - last_msg.rx_millis) <= CAVI_TIMEOUT;

    if (same_message && within_timeout) {
      last_msg.rx_millis = curr_msg.rx_millis;
      last_msg.dup_count++;
      Serial.print("Received: net=");
      Serial.print(last_msg.net);
      Serial.print(" dev=");
      Serial.print(last_msg.dev);
      Serial.print(" msg=");
      Serial.print(cavi_msgtostr(last_msg.msg));
      Serial.print(" count=");
      Serial.println(last_msg.dup_count);
      if (last_msg.dup_count == CAVI_MINCOUNT) {
        snprintf(jsonStr, sizeof(jsonStr), "{\"device\":%lu,\"message\":\"%s\"}", (unsigned long)last_msg.dev, cavi_msgtostr(last_msg.msg));
        snprintf(topicStr, sizeof(topicStr), "%s/%lu", MQTT_TOPIC, (unsigned long)last_msg.dev);
        if (mqttclient.connected()) {
          mqttclient.publish(topicStr, jsonStr);
        }
        Serial.println("Published to MQTT");
      }
    } else {
      memcpy(&last_msg, &curr_msg, sizeof(struct cavi_message));
      last_msg.dup_count = 1;
      Serial.print("New message: net=");
      Serial.print(last_msg.net);
      Serial.print(" dev=");
      Serial.print(last_msg.dev);
      Serial.print(" msg=");
      Serial.println(cavi_msgtostr(last_msg.msg));
    }
  }

  if (Serial.available() > 0) {
    inChar = Serial.read();
    if (inChar == '\n' || inChar == '\r') {
      if (serialArrayIndex > 0) {
        serialArray[serialArrayIndex] = '\0';
        Serial.println();
        sendCaviCommand(serialArray);
        serialArrayIndex = 0;
      }
    } else if (inChar == '\b' || inChar == 127) {
      if (serialArrayIndex > 0) {
        serialArrayIndex--;
        Serial.print("\b \b");
      }
    } else if (serialArrayIndex < (int)sizeof(serialArray) - 1) {
      serialArray[serialArrayIndex++] = (char)inChar;
      Serial.write((char)inChar);
    }
  }

  delay(1);
}
