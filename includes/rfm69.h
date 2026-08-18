#pragma once

#include <Arduino.h>

bool rfm69_setup();
int cavi_sendmsg(uint32_t netid, uint32_t devid, uint8_t msg);
void cavi_enable_rx();
void cavi_disable_rx();
int cavi_try_rxmsg(uint32_t *netid, uint32_t *devid, uint8_t *msg);
const char *cavi_msgtostr(uint8_t msg);
