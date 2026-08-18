#pragma once

// Sensitive credentials are stored in includes/secrets.h.
// Copy includes/secrets.h.example to includes/secrets.h and fill in your values.
#include "secrets.h"

#define MQTT_DISABLED          false
#define MQTT_TOPIC             "cavius"
#define MQTT_CMD_TOPIC         "cavius/cmd"
#define MQTT_STATUS_TOPIC      "cavius/status"
#define HA_DISCOVERY_ENABLED   false
#define HA_DISCOVERY_PREFIX    "homeassistant"

#define MQTT_USE_INSECURE      true
#define CAVI_TIMEOUT           2000
#define CAVI_MINCOUNT          10
#define CAVI_GROUP             893480
