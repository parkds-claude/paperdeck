# 종이덱 메모 화면(Xteink X4, ESP32-C3). ESP-IDF 5.5 로 빌드한다. README.md 참고.
cmake_minimum_required(VERSION 3.16)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../hangul-memo")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(x4-memo)
