// eenk — English UI strings (reference and fallback table)
//
// Must cover every StrId (enforced at compile time). Footer buttons, header,
// dialog and settings-row titles are uppercased at render time; QS_TOGGLE_*
// labels are drawn as written.
#include "I18nTables.h"

namespace {

using I18n::detail::Entry;

// clang-format off
constexpr Entry kEntries[] = {

    // ── Footer buttons ──────────────────────────────────────────────────────────
    {StrId::BTN_BACK, "Back"},
    {StrId::BTN_CANCEL, "Cancel"},
    {StrId::BTN_CONFIRM, "Confirm"},
    {StrId::BTN_SELECT, "Select"},
    {StrId::BTN_PREV, "Prev"},
    {StrId::BTN_NEXT, "Next"},
    {StrId::BTN_OPEN, "Open"},
    {StrId::BTN_OPTIONS, "Options"},
    {StrId::BTN_SAVE_EXIT, "Save & Exit"},
    {StrId::BTN_CHANGE, "Change"},
    {StrId::BTN_EXIT, "Exit"},
    {StrId::BTN_GO, "Go"},
    {StrId::BTN_UP, "Up"},
    {StrId::BTN_DOWN, "Down"},

    // ── Generic system screens ──────────────────────────────────────────────────
    {StrId::SLEEPING, "Sleeping..."},
    {StrId::LOADING, "Loading..."},
    {StrId::SAVING_PROGRESS, "Saving Progress..."},
    {StrId::BATTERY_DEPLETED, "Battery Depleted"},
    {StrId::BATTERY_CHARGING_FMT, "CHRG %d%%"},
    {StrId::BOOK_READER, "Book Reader"},
    {StrId::USB_CONNECTED, "USB Connected"},
    {StrId::USB_DO_NOT_UNPLUG, "Please do not unplug or power off."},
    {StrId::SIZE_BYTES_FMT, "%u B"},
    {StrId::SIZE_KB_FMT, "%u KB"},
    {StrId::SIZE_MB_INT_FMT, "%u MB"},
    {StrId::SIZE_MB_DEC_FMT, "%u.%u MB"},
    {StrId::SIZE_MB_FLOAT_FMT, "%.1f MB"},

    // ── Quick settings ──────────────────────────────────────────────────────────
    {StrId::QS_TITLE, "Quick Settings"},
    {StrId::QS_BRIGHTNESS, "Brightness"},
    {StrId::QS_WARMTH, "Warmth"},
    {StrId::QS_TOGGLE_LIGHT, "LIGHT"},
    {StrId::QS_TOGGLE_SWIPE, "SWIPE"},
    {StrId::QS_TOGGLE_CHOICES, "CHOICES"},
    {StrId::QS_TOGGLE_SLEEP, "SLEEP DEVICE"},

    // ── Settings view ───────────────────────────────────────────────────────────
    {StrId::SET_TITLE, "Options"},
    {StrId::SET_STORY_FONT, "Story Font"},
    {StrId::SET_CHOICE_FONT, "Choice Font"},
    {StrId::SET_MARGIN, "Margin"},
    {StrId::SET_FULL_REFRESH, "Full Refresh"},
    {StrId::SET_SLEEP_SAVE, "Sleep & Save"},
    {StrId::SET_OVERRIDE_FONT, "Override Story Font"},
    {StrId::SET_SWITCH_FIRMWARE, "Switch Firmware"},
    {StrId::SET_SD_FIRMWARE_UPDATE, "SD Firmware Update"},
    {StrId::SET_FIRMWARE, "Firmware"},
    {StrId::SET_LANGUAGE, "Language"},
    {StrId::VAL_DEFAULT, "Default"},
    {StrId::VAL_ON, "On"},
    {StrId::VAL_OFF, "Off"},
    {StrId::VAL_NEVER, "Never"},
    {StrId::VAL_OTHER_SLOT, "Other slot"},
    {StrId::VAL_MARGIN_TIGHT, "8 px (Tight)"},
    {StrId::VAL_MARGIN_NORMAL, "16 px (Normal)"},
    {StrId::VAL_MARGIN_WIDE, "24 px (Wide)"},
    {StrId::VAL_MARGIN_EXTRA_WIDE, "32 px (Extra Wide)"},
    {StrId::VAL_REFRESH_EVERY_FMT, "Every %u updates"},
    {StrId::VAL_SLEEP_1MIN, "1 minute"},
    {StrId::VAL_SLEEP_2MIN, "2 minutes"},
    {StrId::VAL_SLEEP_5MIN, "5 minutes"},

    // ── Library ─────────────────────────────────────────────────────────────────
    {StrId::LIB_BADGE_LOADED, "[LOADED]"},
    {StrId::LIB_EMPTY_1, "No content found."},
    {StrId::LIB_EMPTY_2, "Copy .bin or .epub files to"},
    {StrId::LIB_EMPTY_3, "stories/ or books/ on the SD card."},
    {StrId::LIB_NO_SD_1, "SD card not mounted."},
    {StrId::LIB_NO_SD_2, "Check card is inserted and"},
    {StrId::LIB_NO_SD_3, "formatted as FAT32 (not exFAT)."},
    {StrId::LIB_RESUMING_BOOK, "Resuming book..."},
    {StrId::LIB_OPENING_BOOK, "Opening book..."},
    {StrId::LIB_RESUMING_STORY, "Resuming story..."},
    {StrId::LIB_LOADING_STORY, "Loading story..."},
    {StrId::LIB_FULL_FMT, "Library full (%d)"},

    // ── Boot / story loading errors (main.cpp) ──────────────────────────────────
    {StrId::ERR_SYSTEM_TITLE, "eenk System Error"},
    {StrId::ERR_SD_TITLE, "SD Error"},
    {StrId::ERR_BOOK_TITLE, "Book Error"},
    {StrId::ERR_SD_MOUNT_BACK, "Failed to mount SD card.\n\nPress BACK to return to menu."},
    {StrId::ERR_NO_BOOK_BACK, "No book selected.\n\nPress BACK to return to menu."},
    {StrId::ERR_OPEN_BOOK_BACK, "Failed to open book.\n\nPress BACK to return to menu."},
    {StrId::ERR_SD_UNSUPPORTED, "SD card not supported on this build."},
    {StrId::ERR_STORY_NOT_FOUND_FMT, "Selected story not found: %s"},
    {StrId::ERR_NO_STORY_SELECTED, "No story selected. Please return to the menu."},
    {StrId::ERR_STORY_READ, "Failed to read story file or file is empty."},
    {StrId::ERR_STORY_TOO_LARGE_FMT, "Story is too large! Max supported size is %.2f MB."},
    {StrId::ERR_STORY_INVALID, "Story could not be read (missing or invalid metadata)."},
    {StrId::ERR_STORY_STREAM, "Failed to stream story to flash"},
    {StrId::ERR_STORY_NO_CACHE, "Cache partition missing and story too large for heap."},
    {StrId::ERR_NO_BIN_STORIES, "No .bin stories found in /stories/ folder"},
    {StrId::ERR_NO_SD, "No SD card detected or mount failed"},
    {StrId::ERR_NO_STORY, "No story available."},
    {StrId::ERR_REBOOT_HINT, "\n\nPress any button to reboot to the menu."},

    // ── Story runtime (engine/) ─────────────────────────────────────────────────
    {StrId::STORY_THE_END, "The End"},
    {StrId::STORY_MENU_TITLE, "Story Menu"},
    {StrId::STORY_MENU_SAVE_EXIT, "Save and exit"},
    {StrId::STORY_MENU_REWIND_LAST, "Rewind to last checkpoint"},
    {StrId::STORY_MENU_REWIND_TO, "Rewind to..."},
    {StrId::STORY_MENU_RESTART, "Restart story"},
    {StrId::STORY_MENU_SWITCH_TO_FMT, "Switch to %s"},
    {StrId::STORY_MENU_SWITCH_FW, "Switch firmware"},
    {StrId::SAVE_FAILED_TITLE, "Save Failed"},
    {StrId::SAVE_FAILED_LOW_MEM_RESTART, "Memory too low to save progress.\nPlease restart the device soon."},
    {StrId::SAVE_FAILED_LOW_MEM, "Could not save progress.\nMemory is too low."},
    {StrId::SAVE_FAILED_SWITCH_CANCELLED, "Could not save progress.\nSwitch cancelled."},
    {StrId::STORY_ERROR_TITLE, "Story Error"},
    {StrId::STORY_ERROR_INTRO, "A story error occurred:\n\n"},
    {StrId::STORY_ERROR_UNKNOWN, "Unknown runtime assert"},
    {StrId::STORY_ERROR_ASK_REWIND, "\n\nRewind to last checkpoint?"},
    {StrId::STORY_ERROR_ASK_RESTART, "\n\nRestart story?"},
    {StrId::CONFIRM_REWIND_TITLE, "Confirm Rewind"},
    {StrId::CONFIRM_REWIND_LAST_MSG, "Are you sure you want to rewind to the last checkpoint?\n\nCurrent progress will be lost."},
    {StrId::CONFIRM_REWIND_TO_FMT, "Are you sure you want to rewind to \"%s\"?\n\nProgress after this point will be lost."},
    {StrId::CONFIRM_RESTART_TITLE, "Confirm Restart"},
    {StrId::CONFIRM_RESTART_MSG, "Are you sure you want to restart?\n\nProgress will be lost."},
    {StrId::SWITCH_SAVE_BOOT_FMT, "Save progress and boot %s?\n\nDevice will restart."},
    {StrId::SWITCH_SAVE_BOOT_OTHER, "Save progress and boot the other OTA slot?\n\nDevice will restart."},
    {StrId::SWITCH_FAILED_CORRUPT_OR_OTA, "Other firmware is corrupted or\nOTA switch failed."},

    // ── EPUB reader (book/) ─────────────────────────────────────────────────────
    {StrId::BOOK_MENU_TITLE, "Book Menu"},
    {StrId::BOOK_TOC, "Table of Contents"},
    {StrId::BOOK_EXIT_TO_LIBRARY, "Exit to Library"},
    {StrId::BOOK_RESUME, "Resume"},
    {StrId::BOOK_CHAPTER_FMT, "Chapter %u"},
    {StrId::BOOK_FALLBACK_TITLE, "Book"},
    {StrId::BOOK_UNTITLED, "Untitled"},
    {StrId::BOOK_PAGE_SUFFIX_FMT, " - p. %u/%u (%d%%)"},
    {StrId::BOOK_EXIT_TITLE, "Exit Reader"},
    {StrId::BOOK_EXIT_MSG, "Do you want to exit to the menu?"},

    // ── Firmware switch / SD update (fwupdate/) ─────────────────────────────────
    {StrId::FW_SWITCH_ASK_TITLE, "Switch firmware?"},
    {StrId::FW_SWITCH_FAILED_TITLE, "Switch failed"},
    {StrId::FW_SWITCHING_TITLE, "Switching firmware"},
    {StrId::FW_RESTARTING, "Restarting..."},
    {StrId::FW_NO_VALID_OTHER, "No valid firmware found in the other OTA slot."},
    {StrId::FW_BOOT_FMT, "Boot %s?\n\nDevice will restart."},
    {StrId::FW_BOOT_OTHER, "Boot the firmware in the other OTA slot?\n\nDevice will restart."},
    {StrId::FW_CORRUPT_REFLASH, "Other firmware is corrupted.\nReflash from SD card."},
    {StrId::FW_CORRUPT_SELECT_BIN, "Other firmware is corrupted.\nSelect a .bin file to reflash."},
    {StrId::FW_OTA_SWITCH_ERROR, "Could not update OTA boot slot."},
    {StrId::FW_RECOVERY_TITLE, "Recovery Mode"},
    {StrId::FW_SD_UPDATE_TITLE, "SD Card Firmware Update"},
    {StrId::FW_SD_NOT_MOUNTED, "SD card not mounted.\n\nCheck card is inserted and\nformatted as FAT32 (not exFAT)."},
    {StrId::FW_NO_BIN_FOUND, "No .bin files found.\n\nPlace a firmware .bin anywhere on the SD card."},
    {StrId::FW_SWITCH_INSTANT_FMT, "Switch to %s (instant)"},
    {StrId::FW_OTHER_SLOT, "other slot"},
    {StrId::FW_CACHED_SUFFIX, " [cached]"},
    {StrId::FW_SELECT_TITLE, "Select firmware"},
    {StrId::FW_VALIDATING, "Validating firmware..."},
    {StrId::FW_UPDATING, "Updating firmware..."},
    {StrId::FW_UPDATE_FAILED_TITLE, "Update failed"},
    {StrId::FW_ALREADY_CACHED, "\n\nAlready in the other OTA slot.\nSwitch now without reflashing?"},
    {StrId::FW_UPDATE_ASK_TITLE, "Update firmware?"},
    {StrId::FW_DO_NOT_POWER_OFF, "\n\nDo not power off during the update."},
    {StrId::FW_UPDATE_COMPLETE_TITLE, "Update complete"},
    {StrId::FW_ERR_OPEN, "Cannot open file"},
    {StrId::FW_ERR_INVALID, "Invalid firmware file"},
    {StrId::FW_ERR_TOO_LARGE, "Firmware too large for partition"},
    {StrId::FW_ERR_TOO_SMALL, "Firmware file is too small"},
    {StrId::FW_ERR_WRONG_DEVICE, "Firmware is for a different device"},
    {StrId::FW_ERR_WRITE, "Firmware write failed"},

    // ── Z-machine parser runtime ────────────────────────────────────────────────
    {StrId::Z_TAB_MOVE, "MOVE"},
    {StrId::Z_TAB_ACTIONS, "ACT"},
    {StrId::Z_TAB_WORDS, "WORDS"},
    {StrId::Z_TAB_HISTORY, "HIST"},
    {StrId::Z_PROMPT_PLACEHOLDER, "> Tap or type..."},
    {StrId::Z_CHAR_PROMPT, "Press a key to continue"},
    {StrId::Z_BTN_CONTINUE, "CONTINUE"},
    {StrId::Z_KB_PROMPT, "Enter command"},
    {StrId::Z_KB_OK, "OK"},
    {StrId::Z_MENU_UNDO, "Undo Last Turn"},
    {StrId::Z_MENU_SCORE_TURNS_FMT, "Score %d · %d turns"},
    {StrId::Z_NOTE_UNDID, "[Undid last turn.]"},
    {StrId::Z_NOTE_RESUMED, "[Resumed saved game.]"},
    {StrId::Z_STORY_ENDED, "[Story ended.]"},
};
// clang-format on

constexpr I18n::detail::Table kTable = I18n::detail::buildTable(kEntries);
static_assert(I18n::detail::noDuplicates(kEntries), "duplicate string id");
static_assert(I18n::detail::isComplete(kTable),
              "English is the fallback table: every StrId needs an entry");

} // namespace

const I18n::detail::Table &I18n::detail::tableEn() { return kTable; }
