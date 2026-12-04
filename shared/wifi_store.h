#pragma once
//
// wifi_store — 아는 Wi-Fi(이름 · 비밀번호)를 5개까지 NVS 에 둔다. 가장 최근에 붙은 것이 앞이다.
//   비밀번호는 암호화 없이 남는다(기기를 잃으면 새어 나갈 수 있다. 사용자에게 알림, 2026-12-03).
//   기록 · 화면에 비밀번호를 보이지 않는다.
//
#include <string>
#include <vector>

namespace wifistore {

const int MAX_NETS = 5;

struct Net {
  std::string ssid;
  std::string pass;  // 열린 Wi-Fi 는 ""
};

std::vector<Net> load();
// 맨 앞에 넣는다. 같은 이름은 바꿔 넣고, 5개를 넘으면 가장 오래된 것을 뺀다.
bool remember(const std::string& ssid, const std::string& pass);
const Net* find(const std::vector<Net>& v, const std::string& ssid);

}  // namespace wifistore
