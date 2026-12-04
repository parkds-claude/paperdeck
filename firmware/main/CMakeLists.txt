# X4 메모 화면. PaperDIY 판과 함께 쓰는 모듈(받기 · 저장 · 메모 앱 보내기 · 이름 · 상태 글)은
# paperdiy-memo/main 의 파일을 그대로 빌드한다. X4 에만 있는 것: 패널(epd) · 그림판 · 화면 · 단추 · 메인.
# 주의: screen.h · wifi_menu.h 는 두 폴더에 다 있다. 공유 .cpp 가 이 둘을 부르면 PaperDIY 것이 불린다
# (따옴표 include 는 그 파일의 폴더를 먼저 본다). 지금은 부르지 않는다. 부르게 되면 X4 판으로 옮긴다.
set(PD "${CMAKE_CURRENT_LIST_DIR}/../../shared")
# BLE 키보드 바로 받기(2026-12-04): Stick 의 순수 모듈(광고 읽기 · 키 보고서 풀기)을 함께 쓴다.
# 그 폴더에는 board.h 가 있어 포함 경로에 넣지 않는다. kbd_ble.cpp 가 길로 부른다.
set(CK "${CMAKE_CURRENT_LIST_DIR}/../../shared")
# Stick(ESP-NOW) 받기는 선택이다(CONFIG_X4_STICK_RX). 끄면 같은 함수의 빈 판(radio_none)을 쓴다.
set(RADIO "radio_none.cpp")  # 공개판: Stick(ESP-NOW) 받기 없음
idf_component_register(
  SRCS "main.cpp" "epd.cpp" "canvas.cpp" "board.cpp" "ladder.cpp" "view.cpp" "screen.cpp" "wifi_menu.cpp"
       "book.cpp" "wave.cpp" "reader.cpp" "hidmap.cpp" "keyin.cpp" "kbd_ble.cpp" "hotkey.cpp"
       "${CK}/ble_adv.cpp" "${CK}/kb_report.cpp"
       "${RADIO}" "${PD}/storage.cpp" "${PD}/memo_name.cpp" "${PD}/memo_files.cpp"
       "${PD}/sync_plan.cpp" "${PD}/wifi_store.cpp" "${PD}/wifi_sync.cpp" "${PD}/status_text.cpp"
       "${PD}/clock_text.cpp"
  INCLUDE_DIRS "."
  PRIV_INCLUDE_DIRS "${PD}"
  REQUIRES hangul-memo
  PRIV_REQUIRES bt esp_driver_spi esp_driver_gpio esp_adc esp_wifi esp_netif esp_event nvs_flash esp_timer
                vfs esp_partition esp_http_client mbedtls
  EMBED_FILES "font/hmf26.bin" "font/hmf19.bin" "art/off.bin")
