#pragma once

#include <cstdint>

#include "esp_idf_version.h"

typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1

typedef struct {
  uint8_t peer_addr[6];
  uint8_t channel;
  bool encrypt;
} esp_now_peer_info_t;

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
typedef struct {
  int rssi;
} wifi_pkt_rx_ctrl_t;

typedef struct {
  uint8_t *src_addr;
  uint8_t *des_addr;
  wifi_pkt_rx_ctrl_t *rx_ctrl;
} esp_now_recv_info_t;

typedef void (*esp_now_recv_cb_t)(const esp_now_recv_info_t *info, const uint8_t *data, int len);
#else
typedef void (*esp_now_recv_cb_t)(const uint8_t *mac, const uint8_t *data, int len);
#endif

esp_err_t esp_now_init();
esp_err_t esp_now_register_recv_cb(esp_now_recv_cb_t cb);
esp_err_t esp_now_add_peer(const esp_now_peer_info_t *peer);
esp_err_t esp_now_del_peer(const uint8_t *mac);
bool esp_now_is_peer_exist(const uint8_t *mac);
esp_err_t esp_now_send(const uint8_t *mac, const uint8_t *data, int len);
