#include "wifi_store.h"

#include <cstdio>

#include "esp_log.h"
#include "nvs.h"

namespace wifistore {

namespace {

const char* TAG = "wifistore";
const char* NS = "wifinets";

bool getStr(nvs_handle_t h, const char* key, std::string& out) {
  size_t len = 0;
  if (nvs_get_str(h, key, nullptr, &len) != ESP_OK || len == 0) return false;
  std::string s(len, '\0');
  if (nvs_get_str(h, key, &s[0], &len) != ESP_OK) return false;
  s.resize(len - 1);  // 끝의 '\0'
  out.swap(s);
  return true;
}

}  // namespace

std::vector<Net> load() {
  std::vector<Net> out;
  nvs_handle_t h;
  if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) return out;
  for (int i = 0; i < MAX_NETS; ++i) {
    char ks[12], kp[12];
    std::snprintf(ks, sizeof(ks), "s%d", i);
    std::snprintf(kp, sizeof(kp), "p%d", i);
    Net n;
    if (!getStr(h, ks, n.ssid) || n.ssid.empty()) continue;
    getStr(h, kp, n.pass);
    out.push_back(n);
  }
  nvs_close(h);
  return out;
}

const Net* find(const std::vector<Net>& v, const std::string& ssid) {
  for (const Net& n : v) {
    if (n.ssid == ssid) return &n;
  }
  return nullptr;
}

bool remember(const std::string& ssid, const std::string& pass) {
  std::vector<Net> v = load();
  std::vector<Net> next;
  Net first;
  first.ssid = ssid;
  first.pass = pass;
  next.push_back(first);
  for (const Net& n : v) {
    if (n.ssid != ssid && (int)next.size() < MAX_NETS) next.push_back(n);
  }
  nvs_handle_t h;
  if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return false;
  // 먼저 덮어쓰고 남는 칸만 지운다. 중간에 실패해도 기억한 것을 한꺼번에 잃지 않는다.
  bool ok = true;
  for (int i = 0; i < MAX_NETS; ++i) {
    char ks[12], kp[12];
    std::snprintf(ks, sizeof(ks), "s%d", i);
    std::snprintf(kp, sizeof(kp), "p%d", i);
    if (i < (int)next.size()) {
      ok = nvs_set_str(h, ks, next[(size_t)i].ssid.c_str()) == ESP_OK &&
           nvs_set_str(h, kp, next[(size_t)i].pass.c_str()) == ESP_OK;
      if (!ok) break;
    } else {
      nvs_erase_key(h, ks);  // 없으면 ESP_ERR_NVS_NOT_FOUND, 괜찮다
      nvs_erase_key(h, kp);
    }
  }
  if (ok) ok = nvs_commit(h) == ESP_OK;
  nvs_close(h);
  if (!ok) ESP_LOGE(TAG, "아는 Wi-Fi 를 적지 못했다");
  return ok;
}

}  // namespace wifistore
