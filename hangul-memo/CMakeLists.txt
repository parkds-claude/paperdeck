# ESP-IDF 부품으로 쓸 때의 빌드 파일(CoreInk 수신기 · PaperDIY 화면 펌웨어가 함께 쓴다).
# 맥 시험은 test/run_tests.sh 로 한다. 부품 이름은 폴더 이름(hangul-memo)이다.
file(GLOB HM_SRCS "${CMAKE_CURRENT_LIST_DIR}/src/*/*.cpp")
idf_component_register(SRCS ${HM_SRCS} INCLUDE_DIRS "src")
