// eenk — English UI strings (reference table)
//
// Every other lang_<code>.h must define exactly the same keys. Keep *_FMT
// printf conversions identical across languages. Footer buttons, header,
// dialog and settings-row titles are uppercased at render time; the
// QS_TOGGLE_* labels are drawn as written.
#pragma once

namespace Str {

// ── Footer buttons ──────────────────────────────────────────────────────────
inline constexpr const char *BTN_BACK = "Back";
inline constexpr const char *BTN_CANCEL = "Cancel";
inline constexpr const char *BTN_CONFIRM = "Confirm";
inline constexpr const char *BTN_SELECT = "Select";
inline constexpr const char *BTN_PREV = "Prev";
inline constexpr const char *BTN_NEXT = "Next";
inline constexpr const char *BTN_OPEN = "Open";
inline constexpr const char *BTN_OPTIONS = "Options";
inline constexpr const char *BTN_SAVE_EXIT = "Save & Exit";
inline constexpr const char *BTN_CHANGE = "Change";
inline constexpr const char *BTN_EXIT = "Exit";
inline constexpr const char *BTN_GO = "Go";
inline constexpr const char *BTN_UP = "Up";
inline constexpr const char *BTN_DOWN = "Down";

// ── Generic system screens ──────────────────────────────────────────────────
inline constexpr const char *SLEEPING = "Sleeping...";
inline constexpr const char *LOADING = "Loading...";
inline constexpr const char *SAVING_PROGRESS = "Saving Progress...";
inline constexpr const char *BATTERY_DEPLETED = "Battery Depleted";
inline constexpr const char *BATTERY_CHARGING_FMT = "CHRG %d%%";
inline constexpr const char *BOOK_READER = "Book Reader";
inline constexpr const char *USB_CONNECTED = "USB Connected";
inline constexpr const char *USB_DO_NOT_UNPLUG = "Please do not unplug or power off.";
inline constexpr const char *SIZE_BYTES_FMT = "%u B";
inline constexpr const char *SIZE_KB_FMT = "%u KB";
inline constexpr const char *SIZE_MB_INT_FMT = "%u MB";
inline constexpr const char *SIZE_MB_DEC_FMT = "%u.%u MB";
inline constexpr const char *SIZE_MB_FLOAT_FMT = "%.1f MB";

// ── Quick settings ──────────────────────────────────────────────────────────
inline constexpr const char *QS_TITLE = "Quick Settings";
inline constexpr const char *QS_BRIGHTNESS = "Brightness";
inline constexpr const char *QS_WARMTH = "Warmth";
inline constexpr const char *QS_TOGGLE_LIGHT = "LIGHT";
inline constexpr const char *QS_TOGGLE_SWIPE = "SWIPE";
inline constexpr const char *QS_TOGGLE_CHOICES = "CHOICES";
inline constexpr const char *QS_TOGGLE_SLEEP = "SLEEP DEVICE";

// ── Settings view ───────────────────────────────────────────────────────────
inline constexpr const char *SET_TITLE = "Options";
inline constexpr const char *SET_STORY_FONT = "Story Font";
inline constexpr const char *SET_CHOICE_FONT = "Choice Font";
inline constexpr const char *SET_MARGIN = "Margin";
inline constexpr const char *SET_FULL_REFRESH = "Full Refresh";
inline constexpr const char *SET_SLEEP_SAVE = "Sleep & Save";
inline constexpr const char *SET_OVERRIDE_FONT = "Override Story Font";
inline constexpr const char *SET_SWITCH_FIRMWARE = "Switch Firmware";
inline constexpr const char *SET_SD_FIRMWARE_UPDATE = "SD Firmware Update";
inline constexpr const char *SET_FIRMWARE = "Firmware";
inline constexpr const char *VAL_DEFAULT = "Default";
inline constexpr const char *VAL_ON = "On";
inline constexpr const char *VAL_OFF = "Off";
inline constexpr const char *VAL_NEVER = "Never";
inline constexpr const char *VAL_OTHER_SLOT = "Other slot";
inline constexpr const char *VAL_MARGIN_TIGHT = "8 px (Tight)";
inline constexpr const char *VAL_MARGIN_NORMAL = "16 px (Normal)";
inline constexpr const char *VAL_MARGIN_WIDE = "24 px (Wide)";
inline constexpr const char *VAL_MARGIN_EXTRA_WIDE = "32 px (Extra Wide)";
inline constexpr const char *VAL_REFRESH_EVERY_FMT = "Every %u updates";
inline constexpr const char *VAL_SLEEP_1MIN = "1 minute";
inline constexpr const char *VAL_SLEEP_2MIN = "2 minutes";
inline constexpr const char *VAL_SLEEP_5MIN = "5 minutes";

// ── Library ─────────────────────────────────────────────────────────────────
inline constexpr const char *LIB_BADGE_LOADED = "[LOADED]";
inline constexpr const char *LIB_EMPTY_1 = "No content found.";
inline constexpr const char *LIB_EMPTY_2 = "Copy .bin or .epub files to";
inline constexpr const char *LIB_EMPTY_3 = "stories/ or books/ on the SD card.";
inline constexpr const char *LIB_NO_SD_1 = "SD card not mounted.";
inline constexpr const char *LIB_NO_SD_2 = "Check card is inserted and";
inline constexpr const char *LIB_NO_SD_3 = "formatted as FAT32 (not exFAT).";
inline constexpr const char *LIB_RESUMING_BOOK = "Resuming book...";
inline constexpr const char *LIB_OPENING_BOOK = "Opening book...";
inline constexpr const char *LIB_RESUMING_STORY = "Resuming story...";
inline constexpr const char *LIB_LOADING_STORY = "Loading story...";

// ── Boot / story loading errors (main.cpp) ──────────────────────────────────
inline constexpr const char *ERR_SYSTEM_TITLE = "eenk System Error";
inline constexpr const char *ERR_SD_TITLE = "SD Error";
inline constexpr const char *ERR_BOOK_TITLE = "Book Error";
inline constexpr const char *ERR_SD_MOUNT_BACK = "Failed to mount SD card.\n\nPress BACK to return to menu.";
inline constexpr const char *ERR_NO_BOOK_BACK = "No book selected.\n\nPress BACK to return to menu.";
inline constexpr const char *ERR_OPEN_BOOK_BACK = "Failed to open book.\n\nPress BACK to return to menu.";
inline constexpr const char *ERR_SD_UNSUPPORTED = "SD card not supported on this build.";
inline constexpr const char *ERR_STORY_NOT_FOUND_FMT = "Selected story not found: %s";
inline constexpr const char *ERR_NO_STORY_SELECTED = "No story selected. Please return to the menu.";
inline constexpr const char *ERR_STORY_READ = "Failed to read story file or file is empty.";
inline constexpr const char *ERR_STORY_TOO_LARGE_FMT = "Story is too large! Max supported size is %.2f MB.";
inline constexpr const char *ERR_STORY_INVALID = "Story could not be read (missing or invalid metadata).";
inline constexpr const char *ERR_STORY_STREAM = "Failed to stream story to flash";
inline constexpr const char *ERR_STORY_NO_CACHE = "Cache partition missing and story too large for heap.";
inline constexpr const char *ERR_NO_BIN_STORIES = "No .bin stories found in /stories/ folder";
inline constexpr const char *ERR_NO_SD = "No SD card detected or mount failed";
inline constexpr const char *ERR_NO_STORY = "No story available.";
inline constexpr const char *ERR_REBOOT_HINT = "\n\nPress any button to reboot to the menu.";

// ── Story runtime (engine/) ─────────────────────────────────────────────────
inline constexpr const char *STORY_THE_END = "The End";
inline constexpr const char *STORY_MENU_TITLE = "Story Menu";
inline constexpr const char *STORY_MENU_SAVE_EXIT = "Save and exit";
inline constexpr const char *STORY_MENU_REWIND_LAST = "Rewind to last checkpoint";
inline constexpr const char *STORY_MENU_REWIND_TO = "Rewind to...";
inline constexpr const char *STORY_MENU_RESTART = "Restart story";
inline constexpr const char *STORY_MENU_SWITCH_TO_FMT = "Switch to %s";
inline constexpr const char *STORY_MENU_SWITCH_FW = "Switch firmware";
inline constexpr const char *SAVE_FAILED_TITLE = "Save Failed";
inline constexpr const char *SAVE_FAILED_LOW_MEM_RESTART = "Memory too low to save progress.\nPlease restart the device soon.";
inline constexpr const char *SAVE_FAILED_LOW_MEM = "Could not save progress.\nMemory is too low.";
inline constexpr const char *SAVE_FAILED_SWITCH_CANCELLED = "Could not save progress.\nSwitch cancelled.";
inline constexpr const char *STORY_ERROR_TITLE = "Story Error";
inline constexpr const char *STORY_ERROR_INTRO = "A story error occurred:\n\n";
inline constexpr const char *STORY_ERROR_UNKNOWN = "Unknown runtime assert";
inline constexpr const char *STORY_ERROR_ASK_REWIND = "\n\nRewind to last checkpoint?";
inline constexpr const char *STORY_ERROR_ASK_RESTART = "\n\nRestart story?";
inline constexpr const char *CONFIRM_REWIND_TITLE = "Confirm Rewind";
inline constexpr const char *CONFIRM_REWIND_LAST_MSG = "Are you sure you want to rewind to the last checkpoint?\n\nCurrent progress will be lost.";
inline constexpr const char *CONFIRM_REWIND_TO_FMT = "Are you sure you want to rewind to \"%s\"?\n\nProgress after this point will be lost.";
inline constexpr const char *CONFIRM_RESTART_TITLE = "Confirm Restart";
inline constexpr const char *CONFIRM_RESTART_MSG = "Are you sure you want to restart?\n\nProgress will be lost.";
inline constexpr const char *SWITCH_SAVE_BOOT_FMT = "Save progress and boot %s?\n\nDevice will restart.";
inline constexpr const char *SWITCH_SAVE_BOOT_OTHER = "Save progress and boot the other OTA slot?\n\nDevice will restart.";
inline constexpr const char *SWITCH_FAILED_CORRUPT_OR_OTA = "Other firmware is corrupted or\nOTA switch failed.";

// ── EPUB reader (book/) ─────────────────────────────────────────────────────
inline constexpr const char *BOOK_MENU_TITLE = "Book Menu";
inline constexpr const char *BOOK_TOC = "Table of Contents";
inline constexpr const char *BOOK_EXIT_TO_LIBRARY = "Exit to Library";
inline constexpr const char *BOOK_RESUME = "Resume";
inline constexpr const char *BOOK_CHAPTER_FMT = "Chapter %u";
inline constexpr const char *BOOK_FALLBACK_TITLE = "Book";
inline constexpr const char *BOOK_UNTITLED = "Untitled";
inline constexpr const char *BOOK_PAGE_SUFFIX_FMT = " - p. %u/%u (%d%%)";
inline constexpr const char *BOOK_EXIT_TITLE = "Exit Reader";
inline constexpr const char *BOOK_EXIT_MSG = "Do you want to exit to the menu?";

// ── Firmware switch / SD update (fwupdate/) ─────────────────────────────────
inline constexpr const char *FW_SWITCH_ASK_TITLE = "Switch firmware?";
inline constexpr const char *FW_SWITCH_FAILED_TITLE = "Switch failed";
inline constexpr const char *FW_SWITCHING_TITLE = "Switching firmware";
inline constexpr const char *FW_RESTARTING = "Restarting...";
inline constexpr const char *FW_NO_VALID_OTHER = "No valid firmware found in the other OTA slot.";
inline constexpr const char *FW_BOOT_FMT = "Boot %s?\n\nDevice will restart.";
inline constexpr const char *FW_BOOT_OTHER = "Boot the firmware in the other OTA slot?\n\nDevice will restart.";
inline constexpr const char *FW_CORRUPT_REFLASH = "Other firmware is corrupted.\nReflash from SD card.";
inline constexpr const char *FW_CORRUPT_SELECT_BIN = "Other firmware is corrupted.\nSelect a .bin file to reflash.";
inline constexpr const char *FW_OTA_SWITCH_ERROR = "Could not update OTA boot slot.";
inline constexpr const char *FW_RECOVERY_TITLE = "Recovery Mode";
inline constexpr const char *FW_SD_UPDATE_TITLE = "SD Card Firmware Update";
inline constexpr const char *FW_SD_NOT_MOUNTED = "SD card not mounted.\n\nCheck card is inserted and\nformatted as FAT32 (not exFAT).";
inline constexpr const char *FW_NO_BIN_FOUND = "No .bin files found.\n\nPlace a firmware .bin anywhere on the SD card.";
inline constexpr const char *FW_SWITCH_INSTANT_FMT = "Switch to %s (instant)";
inline constexpr const char *FW_OTHER_SLOT = "other slot";
inline constexpr const char *FW_CACHED_SUFFIX = " [cached]";
inline constexpr const char *FW_SELECT_TITLE = "Select firmware";
inline constexpr const char *FW_VALIDATING = "Validating firmware...";
inline constexpr const char *FW_UPDATING = "Updating firmware...";
inline constexpr const char *FW_UPDATE_FAILED_TITLE = "Update failed";
inline constexpr const char *FW_ALREADY_CACHED = "\n\nAlready in the other OTA slot.\nSwitch now without reflashing?";
inline constexpr const char *FW_UPDATE_ASK_TITLE = "Update firmware?";
inline constexpr const char *FW_DO_NOT_POWER_OFF = "\n\nDo not power off during the update.";
inline constexpr const char *FW_UPDATE_COMPLETE_TITLE = "Update complete";
inline constexpr const char *FW_ERR_OPEN = "Cannot open file";
inline constexpr const char *FW_ERR_INVALID = "Invalid firmware file";
inline constexpr const char *FW_ERR_TOO_LARGE = "Firmware too large for partition";
inline constexpr const char *FW_ERR_TOO_SMALL = "Firmware file is too small";
inline constexpr const char *FW_ERR_WRONG_DEVICE = "Firmware is for a different device";
inline constexpr const char *FW_ERR_WRITE = "Firmware write failed";

} // namespace Str
