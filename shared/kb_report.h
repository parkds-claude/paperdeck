// 블루투스 키보드 입력 보고서를 [수정 키, 키 6칸]으로 푼다. ESP 머리 파일 없이 맥에서 시험한다.
//
// 키보드마다 보고서 꼴이 다르다.
//   8바이트 이상: [수정 키, 예약, 키 6칸] (부트 꼴, JTK-188 같은 Classic 키보드)
//   7바이트 이하: [수정 키, 키 …] (로지텍 Craft 같은 BLE 키보드는 예약 칸이 없다)
// 예약 칸이 있는 7바이트 꼴이라도 예약 칸은 0 이라 빈 키 칸으로 읽혀 해가 없다.
#pragma once

#include <cstddef>
#include <cstdint>

namespace kbreport {

// data 를 풀어 mod · keys 에 넣는다. 2바이트보다 짧으면 false. 남는 키 칸은 0 으로 채운다.
bool decode(const uint8_t* data, size_t len, uint8_t& mod, uint8_t keys[6]);

}  // namespace kbreport
