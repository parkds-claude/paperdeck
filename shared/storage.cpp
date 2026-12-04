#include "storage.h"

#include <cstring>

#include <sys/stat.h>

#include "esp_littlefs.h"
#include "esp_partition.h"
#include "esp_log.h"
#include "nvs.h"

namespace store {

namespace {

const char* TAG = "store";
const char* BASE = "/memo";
const char* LABEL = "storage";

memofiles::Folder s_folder(BASE);

// 저장 칸이 한 번도 쓰이지 않았는가(앞 8KB 가 모두 0xFF). LittleFS 의 머리 블록 둘이 여기 있다.
bool isBlank() {
  const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, LABEL);
  if (!p) return false;
  uint8_t buf[256];
  for (size_t off = 0; off < 8192; off += sizeof(buf)) {
    if (esp_partition_read(p, off, buf, sizeof(buf)) != ESP_OK) return false;
    for (uint8_t b : buf) {
      if (b != 0xFF) return false;
    }
  }
  return true;
}

esp_err_t registerFs(bool formatIfFailed) {
  esp_vfs_littlefs_conf_t conf;
  memset(&conf, 0, sizeof(conf));
  conf.base_path = BASE;
  conf.partition_label = LABEL;
  conf.format_if_mount_failed = formatIfFailed;
  conf.dont_mount = false;
  return esp_vfs_littlefs_register(&conf);
}

}  // namespace

esp_err_t mount() {
  // 붙이기에 실패했다고 포맷하지 않는다: 잠깐의 읽기 오류로 메모 전체가 지워지면 안 된다.
  esp_err_t err = registerFs(false);
  if (err != ESP_OK && isBlank()) {
    ESP_LOGW(TAG, "빈 저장 칸이라 새로 만든다");
    err = registerFs(true);
  }
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "LittleFS 붙이기 실패: %s", esp_err_to_name(err));
    return err;
  }
  size_t total = 0, used = 0;
  esp_littlefs_info(LABEL, &total, &used);
  ESP_LOGI(TAG, "메모 칸 %u / %u 바이트 씀", (unsigned)used, (unsigned)total);
  return ESP_OK;
}

esp_err_t format() {
  esp_vfs_littlefs_unregister(LABEL);  // 붙어 있지 않으면 오류를 돌려주지만 상관없다
  esp_err_t err = esp_littlefs_format(LABEL);
  if (err != ESP_OK) ESP_LOGE(TAG, "저장 칸 새로 만들기 실패: %s", esp_err_to_name(err));
  return err;
}

bool exists(int n) { return s_folder.exists(n); }

std::vector<int> list() { return s_folder.list(); }

bool load(int n, std::string& out, size_t limit, bool* cut) { return s_folder.load(n, out, limit, cut); }

bool save(int n, const std::string& utf8) {
  if (s_folder.save(n, utf8)) return true;
  ESP_LOGE(TAG, "메모 %d 저장 실패(칸이 모자랄 수 있다). 앞 내용은 그대로 둔다", n);
  return false;
}

std::string nameOf(int n) { return s_folder.nameOf(n); }

int64_t savedAt(int n) {
  const std::string name = s_folder.nameOf(n);
  if (name.empty()) return 0;
  struct stat st;
  if (stat((std::string(BASE) + "/" + name).c_str(), &st) != 0) return 0;
  return (int64_t)st.st_mtime;
}

memofiles::Fix normalize() { return s_folder.normalize(); }

const memofiles::Folder& folder() { return s_folder; }

int newNumber() {
  std::vector<int> l = list();
  return l.empty() ? 1 : l.back() + 1;
}

int lastOpened() {
  nvs_handle_t h;
  int32_t n = 0;
  if (nvs_open("memo", NVS_READONLY, &h) == ESP_OK) {
    nvs_get_i32(h, "last", &n);
    nvs_close(h);
  }
  return (int)n;
}

void setLastOpened(int n) {
  nvs_handle_t h;
  if (nvs_open("memo", NVS_READWRITE, &h) == ESP_OK) {
    nvs_set_i32(h, "last", n);
    nvs_commit(h);
    nvs_close(h);
  }
}

size_t freeBytes() {
  size_t total = 0, used = 0;
  if (esp_littlefs_info(LABEL, &total, &used) != ESP_OK) return 0;
  return total > used ? total - used : 0;
}

}  // namespace store
