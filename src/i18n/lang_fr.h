// eenk — Chaînes d'interface en français
//
// Must define exactly the same keys as lang_en.h (the reference table).
// Typography: a non-breaking space (NBSP) goes before « ? ! : » so the
// punctuation never wraps onto its own line. Apostrophes are plain ASCII
// so every built-in font can render them.
#pragma once

#define EENK_FR_NBSP "\u00A0"

namespace Str {

// ── Boutons du pied de page ─────────────────────────────────────────────────
inline constexpr const char *BTN_BACK = "Retour";
inline constexpr const char *BTN_CANCEL = "Annuler";
inline constexpr const char *BTN_CONFIRM = "Valider";
inline constexpr const char *BTN_SELECT = "Choisir";
inline constexpr const char *BTN_PREV = "Préc.";
inline constexpr const char *BTN_NEXT = "Suiv.";
inline constexpr const char *BTN_OPEN = "Ouvrir";
inline constexpr const char *BTN_OPTIONS = "Options";
inline constexpr const char *BTN_SAVE_EXIT = "Enregistrer";
inline constexpr const char *BTN_CHANGE = "Régler";
inline constexpr const char *BTN_EXIT = "Retour";
inline constexpr const char *BTN_GO = "Lancer";
inline constexpr const char *BTN_UP = "Haut";
inline constexpr const char *BTN_DOWN = "Bas";

// ── Écrans système ──────────────────────────────────────────────────────────
inline constexpr const char *SLEEPING = "Mise en veille...";
inline constexpr const char *LOADING = "Chargement...";
inline constexpr const char *SAVING_PROGRESS = "Sauvegarde...";
inline constexpr const char *BATTERY_DEPLETED = "Batterie épuisée";
inline constexpr const char *BATTERY_CHARGING_FMT = "CHG %d" EENK_FR_NBSP "%%";
inline constexpr const char *BOOK_READER = "Liseuse";
inline constexpr const char *USB_CONNECTED = "USB connecté";
inline constexpr const char *USB_DO_NOT_UNPLUG = "Ne pas débrancher ni éteindre l'appareil.";
inline constexpr const char *SIZE_BYTES_FMT = "%u" EENK_FR_NBSP "o";
inline constexpr const char *SIZE_KB_FMT = "%u" EENK_FR_NBSP "Ko";
inline constexpr const char *SIZE_MB_INT_FMT = "%u" EENK_FR_NBSP "Mo";
inline constexpr const char *SIZE_MB_DEC_FMT = "%u,%u" EENK_FR_NBSP "Mo";
inline constexpr const char *SIZE_MB_FLOAT_FMT = "%.1f" EENK_FR_NBSP "Mo";

// ── Réglages rapides ────────────────────────────────────────────────────────
inline constexpr const char *QS_TITLE = "Réglages rapides";
inline constexpr const char *QS_BRIGHTNESS = "Luminosité";
inline constexpr const char *QS_WARMTH = "Chaleur";
inline constexpr const char *QS_TOGGLE_LIGHT = "LUMIÈRE";
inline constexpr const char *QS_TOGGLE_SWIPE = "GLISSER";
inline constexpr const char *QS_TOGGLE_CHOICES = "CHOIX";
inline constexpr const char *QS_TOGGLE_SLEEP = "METTRE EN VEILLE";

// ── Écran des options ───────────────────────────────────────────────────────
inline constexpr const char *SET_TITLE = "Options";
inline constexpr const char *SET_STORY_FONT = "Police du texte";
inline constexpr const char *SET_CHOICE_FONT = "Police des choix";
inline constexpr const char *SET_MARGIN = "Marges";
inline constexpr const char *SET_FULL_REFRESH = "Rafraîchir";
inline constexpr const char *SET_SLEEP_SAVE = "Veille auto";
inline constexpr const char *SET_OVERRIDE_FONT = "Imposer ma police";
inline constexpr const char *SET_SWITCH_FIRMWARE = "Changer de firmware";
inline constexpr const char *SET_SD_FIRMWARE_UPDATE = "Mise à jour (SD)";
inline constexpr const char *SET_FIRMWARE = "Version";
inline constexpr const char *VAL_DEFAULT = "Par défaut";
inline constexpr const char *VAL_ON = "Activé";
inline constexpr const char *VAL_OFF = "Désactivé";
inline constexpr const char *VAL_NEVER = "Jamais";
inline constexpr const char *VAL_OTHER_SLOT = "Autre partition";
inline constexpr const char *VAL_MARGIN_TIGHT = "8 px (étroites)";
inline constexpr const char *VAL_MARGIN_NORMAL = "16 px (normales)";
inline constexpr const char *VAL_MARGIN_WIDE = "24 px (larges)";
inline constexpr const char *VAL_MARGIN_EXTRA_WIDE = "32 px (très larges)";
inline constexpr const char *VAL_REFRESH_EVERY_FMT = "Tous les %u écrans";
inline constexpr const char *VAL_SLEEP_1MIN = "1 minute";
inline constexpr const char *VAL_SLEEP_2MIN = "2 minutes";
inline constexpr const char *VAL_SLEEP_5MIN = "5 minutes";

// ── Bibliothèque ────────────────────────────────────────────────────────────
inline constexpr const char *LIB_BADGE_LOADED = "[EN COURS]";
inline constexpr const char *LIB_EMPTY_1 = "Aucun contenu trouvé.";
inline constexpr const char *LIB_EMPTY_2 = "Copiez des fichiers .bin ou .epub";
inline constexpr const char *LIB_EMPTY_3 = "dans stories/ ou books/ sur la carte SD.";
inline constexpr const char *LIB_NO_SD_1 = "Carte SD non détectée.";
inline constexpr const char *LIB_NO_SD_2 = "Vérifiez que la carte est insérée";
inline constexpr const char *LIB_NO_SD_3 = "et formatée en FAT32 (pas en exFAT).";
inline constexpr const char *LIB_RESUMING_BOOK = "Reprise du livre...";
inline constexpr const char *LIB_OPENING_BOOK = "Ouverture du livre...";
inline constexpr const char *LIB_RESUMING_STORY = "Reprise de l'histoire...";
inline constexpr const char *LIB_LOADING_STORY = "Chargement...";

// ── Erreurs de démarrage / chargement (main.cpp) ────────────────────────────
inline constexpr const char *ERR_SYSTEM_TITLE = "Erreur système eenk";
inline constexpr const char *ERR_SD_TITLE = "Erreur SD";
inline constexpr const char *ERR_BOOK_TITLE = "Erreur de livre";
inline constexpr const char *ERR_SD_MOUNT_BACK = "Impossible de lire la carte SD.\n\nAppuyez sur RETOUR pour revenir au menu.";
inline constexpr const char *ERR_NO_BOOK_BACK = "Aucun livre sélectionné.\n\nAppuyez sur RETOUR pour revenir au menu.";
inline constexpr const char *ERR_OPEN_BOOK_BACK = "Impossible d'ouvrir le livre.\n\nAppuyez sur RETOUR pour revenir au menu.";
inline constexpr const char *ERR_SD_UNSUPPORTED = "Carte SD non prise en charge par cette version.";
inline constexpr const char *ERR_STORY_NOT_FOUND_FMT = "Histoire introuvable" EENK_FR_NBSP ": %s";
inline constexpr const char *ERR_NO_STORY_SELECTED = "Aucune histoire sélectionnée. Revenez au menu.";
inline constexpr const char *ERR_STORY_READ = "Impossible de lire l'histoire, ou fichier vide.";
inline constexpr const char *ERR_STORY_TOO_LARGE_FMT = "Histoire trop volumineuse" EENK_FR_NBSP "! Taille maximale" EENK_FR_NBSP ": %.2f" EENK_FR_NBSP "Mo.";
inline constexpr const char *ERR_STORY_INVALID = "Histoire illisible (métadonnées absentes ou invalides).";
inline constexpr const char *ERR_STORY_STREAM = "Échec de la copie de l'histoire en mémoire flash";
inline constexpr const char *ERR_STORY_NO_CACHE = "Partition de cache absente et histoire trop volumineuse pour la RAM.";
inline constexpr const char *ERR_NO_BIN_STORIES = "Aucune histoire .bin dans le dossier /stories/";
inline constexpr const char *ERR_NO_SD = "Carte SD absente ou illisible";
inline constexpr const char *ERR_NO_STORY = "Aucune histoire disponible.";
inline constexpr const char *ERR_REBOOT_HINT = "\n\nAppuyez sur un bouton pour revenir au menu.";

// ── Moteur d'histoire (engine/) ─────────────────────────────────────────────
inline constexpr const char *STORY_THE_END = "Fin";
inline constexpr const char *STORY_MENU_TITLE = "Menu";
inline constexpr const char *STORY_MENU_SAVE_EXIT = "Enregistrer et quitter";
inline constexpr const char *STORY_MENU_REWIND_LAST = "Revenir au dernier point de sauvegarde";
inline constexpr const char *STORY_MENU_REWIND_TO = "Revenir à...";
inline constexpr const char *STORY_MENU_RESTART = "Recommencer l'histoire";
inline constexpr const char *STORY_MENU_SWITCH_TO_FMT = "Basculer vers %s";
inline constexpr const char *STORY_MENU_SWITCH_FW = "Changer de firmware";
inline constexpr const char *SAVE_FAILED_TITLE = "Échec de la sauvegarde";
inline constexpr const char *SAVE_FAILED_LOW_MEM_RESTART = "Mémoire insuffisante pour sauvegarder.\nRedémarrez l'appareil rapidement.";
inline constexpr const char *SAVE_FAILED_LOW_MEM = "Impossible de sauvegarder.\nMémoire insuffisante.";
inline constexpr const char *SAVE_FAILED_SWITCH_CANCELLED = "Impossible de sauvegarder.\nChangement annulé.";
inline constexpr const char *STORY_ERROR_TITLE = "Erreur d'histoire";
inline constexpr const char *STORY_ERROR_INTRO = "Une erreur s'est produite dans l'histoire" EENK_FR_NBSP ":\n\n";
inline constexpr const char *STORY_ERROR_UNKNOWN = "Erreur d'exécution inconnue";
inline constexpr const char *STORY_ERROR_ASK_REWIND = "\n\nRevenir au dernier point de sauvegarde" EENK_FR_NBSP "?";
inline constexpr const char *STORY_ERROR_ASK_RESTART = "\n\nRecommencer l'histoire" EENK_FR_NBSP "?";
inline constexpr const char *CONFIRM_REWIND_TITLE = "Revenir en arrière";
inline constexpr const char *CONFIRM_REWIND_LAST_MSG = "Revenir au dernier point de sauvegarde" EENK_FR_NBSP "?\n\nLa progression actuelle sera perdue.";
inline constexpr const char *CONFIRM_REWIND_TO_FMT = "Revenir à «" EENK_FR_NBSP "%s" EENK_FR_NBSP "»" EENK_FR_NBSP "?\n\nLa progression après ce point sera perdue.";
inline constexpr const char *CONFIRM_RESTART_TITLE = "Recommencer";
inline constexpr const char *CONFIRM_RESTART_MSG = "Voulez-vous vraiment recommencer" EENK_FR_NBSP "?\n\nToute la progression sera perdue.";
inline constexpr const char *SWITCH_SAVE_BOOT_FMT = "Sauvegarder et démarrer %s" EENK_FR_NBSP "?\n\nL'appareil va redémarrer.";
inline constexpr const char *SWITCH_SAVE_BOOT_OTHER = "Sauvegarder et démarrer l'autre partition OTA" EENK_FR_NBSP "?\n\nL'appareil va redémarrer.";
inline constexpr const char *SWITCH_FAILED_CORRUPT_OR_OTA = "L'autre firmware est corrompu ou\nle changement OTA a échoué.";

// ── Liseuse EPUB (book/) ────────────────────────────────────────────────────
inline constexpr const char *BOOK_MENU_TITLE = "Menu du livre";
inline constexpr const char *BOOK_TOC = "Table des matières";
inline constexpr const char *BOOK_EXIT_TO_LIBRARY = "Retour à la bibliothèque";
inline constexpr const char *BOOK_RESUME = "Reprendre la lecture";
inline constexpr const char *BOOK_CHAPTER_FMT = "Chapitre %u";
inline constexpr const char *BOOK_FALLBACK_TITLE = "Livre";
inline constexpr const char *BOOK_UNTITLED = "Sans titre";
inline constexpr const char *BOOK_PAGE_SUFFIX_FMT = " - p. %u/%u (%d" EENK_FR_NBSP "%%)";
inline constexpr const char *BOOK_EXIT_TITLE = "Quitter la lecture";
inline constexpr const char *BOOK_EXIT_MSG = "Voulez-vous revenir au menu" EENK_FR_NBSP "?";

// ── Changement / mise à jour du firmware (fwupdate/) ────────────────────────
inline constexpr const char *FW_SWITCH_ASK_TITLE = "Changer de firmware" EENK_FR_NBSP "?";
inline constexpr const char *FW_SWITCH_FAILED_TITLE = "Échec du changement";
inline constexpr const char *FW_SWITCHING_TITLE = "Changement de firmware";
inline constexpr const char *FW_RESTARTING = "Redémarrage...";
inline constexpr const char *FW_NO_VALID_OTHER = "Aucun firmware valide dans l'autre partition OTA.";
inline constexpr const char *FW_BOOT_FMT = "Démarrer %s" EENK_FR_NBSP "?\n\nL'appareil va redémarrer.";
inline constexpr const char *FW_BOOT_OTHER = "Démarrer le firmware de l'autre partition OTA" EENK_FR_NBSP "?\n\nL'appareil va redémarrer.";
inline constexpr const char *FW_CORRUPT_REFLASH = "L'autre firmware est corrompu.\nReflashez-le depuis la carte SD.";
inline constexpr const char *FW_CORRUPT_SELECT_BIN = "L'autre firmware est corrompu.\nChoisissez un fichier .bin à flasher.";
inline constexpr const char *FW_OTA_SWITCH_ERROR = "Impossible de modifier la partition de démarrage.";
inline constexpr const char *FW_RECOVERY_TITLE = "Mode de secours";
inline constexpr const char *FW_SD_UPDATE_TITLE = "Mise à jour depuis la SD";
inline constexpr const char *FW_SD_NOT_MOUNTED = "Carte SD non détectée.\n\nVérifiez que la carte est insérée\net formatée en FAT32 (pas en exFAT).";
inline constexpr const char *FW_NO_BIN_FOUND = "Aucun fichier .bin trouvé.\n\nPlacez un firmware .bin n'importe où sur la carte SD.";
inline constexpr const char *FW_SWITCH_INSTANT_FMT = "Basculer vers %s (immédiat)";
inline constexpr const char *FW_OTHER_SLOT = "l'autre partition";
inline constexpr const char *FW_CACHED_SUFFIX = " [en cache]";
inline constexpr const char *FW_SELECT_TITLE = "Choisir un firmware";
inline constexpr const char *FW_VALIDATING = "Vérification...";
inline constexpr const char *FW_UPDATING = "Mise à jour...";
inline constexpr const char *FW_UPDATE_FAILED_TITLE = "Échec de la mise à jour";
inline constexpr const char *FW_ALREADY_CACHED = "\n\nDéjà présent dans l'autre partition OTA.\nBasculer sans reflasher" EENK_FR_NBSP "?";
inline constexpr const char *FW_UPDATE_ASK_TITLE = "Mettre à jour" EENK_FR_NBSP "?";
inline constexpr const char *FW_DO_NOT_POWER_OFF = "\n\nN'éteignez pas l'appareil pendant la mise à jour.";
inline constexpr const char *FW_UPDATE_COMPLETE_TITLE = "Mise à jour terminée";
inline constexpr const char *FW_ERR_OPEN = "Impossible d'ouvrir le fichier";
inline constexpr const char *FW_ERR_INVALID = "Fichier firmware invalide";
inline constexpr const char *FW_ERR_TOO_LARGE = "Firmware trop gros pour la partition";
inline constexpr const char *FW_ERR_TOO_SMALL = "Fichier firmware trop petit";
inline constexpr const char *FW_ERR_WRONG_DEVICE = "Ce firmware est destiné à un autre appareil";
inline constexpr const char *FW_ERR_WRITE = "Échec de l'écriture du firmware";

} // namespace Str
