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
char jsonStr[128];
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
      char cmd_topic[128];
      snprintf(cmd_topic, sizeof(cmd_topic),
               "%s/button/cavius_test/config", HA_DISCOVERY_PREFIX);

      snprintf(jsonStr, sizeof(jsonStr),
               "{\"name\":\"Cavius Test Alarm\",\"command_topic\":\"%s\",\"payload_press\":\"test\","
               "\"unique_id\":\"cavius_test_cmd\",\"device\":{\""
               "identifiers\":[\"cavius_controller\"],\"name\":\"Cavius Controller\",\"model\":\"Cavius Controller\"}}",
               MQTT_CMD_TOPIC);
      mqttclient.publish(cmd_topic, jsonStr);

      char mute_topic[128];
      snprintf(mute_topic, sizeof(mute_topic),
               "%s/button/cavius_mute/config", HA_DISCOVERY_PREFIX);

      snprintf(jsonStr, sizeof(jsonStr),
               "{\"name\":\"Cavius Mute\",\"command_topic\":\"%s\",\"payload_press\":\"mute\","
               "\"unique_id\":\"cavius_mute_cmd\",\"device\":{\""
               "identifiers\":[\"cavius_controller\"],\"name\":\"Cavius Controller\",\"model\":\"Cavius Controller\"}}",
               MQTT_CMD_TOPIC);
      mqttclient.publish(mute_topic, jsonStr);

      Serial.println("Published HA Discovery for controller");
    } else {
      // Publish smoke alarms
      char discovery_topic[128];
      snprintf(discovery_topic, sizeof(discovery_topic),
               "%s/sensor/cavius_%lu/config", HA_DISCOVERY_PREFIX, (unsigned long)device->id);

      char binary_discovery_topic[128];
      snprintf(binary_discovery_topic, sizeof(binary_discovery_topic),
               "%s/binary_sensor/cavius_%lu/config", HA_DISCOVERY_PREFIX, (unsigned long)device->id);

      char state_topic[128];
      snprintf(state_topic, sizeof(state_topic), "%s/+", MQTT_TOPIC);

      snprintf(jsonStr, sizeof(jsonStr),
               "{\"name\":\"%s\",\"state_topic\":\"%s\",\"value_template\":\"{{ value_json.message }}\","
               "\"unique_id\":\"cavius_%lu\",\"device\":{\""
               "identifiers\":[\"cavius_%lu\"],\"name\":\"%s\",\"model\":\"Cavius Smoke Alarm\"}}",
               device->name, state_topic, (unsigned long)device->id, (unsigned long)device->id, device->name);

      mqttclient.publish(discovery_topic, jsonStr);

      snprintf(jsonStr, sizeof(jsonStr),
               "{\"name\":\"%s Alarm\",\"state_topic\":\"%s\",\"value_template\":\"{{ 'ON' if value_json.message == 'alarm' else 'OFF' }}\","
               "\"payload_on\":\"ON\",\"payload_off\":\"OFF\",\"device_class\":\"smoke\","
               "\"unique_id\":\"cavius_alarm_%lu\",\"device\":{\""
               "identifiers\":[\"cavius_%lu\"],\"name\":\"%s\",\"model\":\"Cavius Smoke Alarm\"}}",
               device->name, state_topic, (unsigned long)device->id, (unsigned long)device->id, device->name);
      mqttclient.publish(binary_discovery_topic, jsonStr);

      Serial.print("Published HA Discovery for ");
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
        snprintf(topicStr, sizeof(topicStr), "%s/%lu", MQTT_TOPIC, (unsigned long)last_msg.net);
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
