// eenk — EenkAppDesc
// Overrides the weak default esp_app_desc in Arduino-ESP32's libesp_app_format.a
// so esp_ota_get_partition_description() and OTA boot switchers read "eenk" and
// EENK_VERSION_STR at fixed offset 0x20 instead of "arduino-lib-builder".
//
// esptool elf2image overwrites app_elf_sha256 in the output .bin automatically.
// efuse block revisions (0..199) and MMU page size (16 => 64 KB) match the
// prebuilt Arduino-ESP32 core defaults across both ESP32-C3 and ESP32-S3.

#include <esp_app_desc.h>
#include <sdkconfig.h>

#include "eenk_version.h"

const __attribute__((section(".rodata_desc"))) esp_app_desc_t esp_app_desc = {
    .magic_word = ESP_APP_DESC_MAGIC_WORD,
    .secure_version = 0,
    .reserv1 = {0, 0},
    .version = EENK_APP_DESC_VERSION,
    .project_name = "eenk",
    .time = __TIME__,
    .date = __DATE__,
    .idf_ver = "v5.5.2",
    .app_elf_sha256 = {0},
    .min_efuse_blk_rev_full = 0,
    .max_efuse_blk_rev_full = 199,
    .mmu_page_size = 16,
    .reserv3 = {0, 0, 0},
    .reserv2 = {0},
};
