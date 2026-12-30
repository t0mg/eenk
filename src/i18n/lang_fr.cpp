// eenk — Chaînes d'interface en français
//
// Ids missing here fall back to English. Keep the printf conversions of
// *_FMT strings identical to English (checked by test_i18n_tables).
// Typography: a non-breaking space goes before « ? ! : » so punctuation never
// wraps onto its own line; apostrophes are plain ASCII so every built-in font
// can render them.
#include "I18nTables.h"

#define EENK_FR_NBSP "\u00A0"

namespace {

using I18n::detail::Entry;

// clang-format off
constexpr Entry kEntries[] = {

    // ── Boutons du pied de page ─────────────────────────────────────────────────
    {StrId::BTN_BACK, "Retour"},
    {StrId::BTN_CANCEL, "Annuler"},
    {StrId::BTN_CONFIRM, "Valider"},
    {StrId::BTN_SELECT, "Choisir"},
    {StrId::BTN_PREV, "Préc."},
    {StrId::BTN_NEXT, "Suiv."},
    {StrId::BTN_OPEN, "Ouvrir"},
    {StrId::BTN_OPTIONS, "Options"},
    {StrId::BTN_SAVE_EXIT, "Enregistrer"},
    {StrId::BTN_CHANGE, "Régler"},
    {StrId::BTN_EXIT, "Retour"},
    {StrId::BTN_GO, "Lancer"},
    {StrId::BTN_UP, "Haut"},
    {StrId::BTN_DOWN, "Bas"},

    // ── Écrans système ──────────────────────────────────────────────────────────
    {StrId::SLEEPING, "Mise en veille..."},
    {StrId::LOADING, "Chargement..."},
    {StrId::SAVING_PROGRESS, "Sauvegarde..."},
    {StrId::BATTERY_DEPLETED, "Batterie épuisée"},
    {StrId::BATTERY_CHARGING_FMT, "CHG %d" EENK_FR_NBSP "%%"},
    {StrId::BOOK_READER, "Liseuse"},
    {StrId::USB_CONNECTED, "USB connecté"},
    {StrId::USB_DO_NOT_UNPLUG, "Ne pas débrancher ni éteindre l'appareil."},
    {StrId::SIZE_BYTES_FMT, "%u" EENK_FR_NBSP "o"},
    {StrId::SIZE_KB_FMT, "%u" EENK_FR_NBSP "Ko"},
    {StrId::SIZE_MB_INT_FMT, "%u" EENK_FR_NBSP "Mo"},
    {StrId::SIZE_MB_DEC_FMT, "%u,%u" EENK_FR_NBSP "Mo"},
    {StrId::SIZE_MB_FLOAT_FMT, "%.1f" EENK_FR_NBSP "Mo"},

    // ── Réglages rapides ────────────────────────────────────────────────────────
    {StrId::QS_TITLE, "Réglages rapides"},
    {StrId::QS_BRIGHTNESS, "Luminosité"},
    {StrId::QS_WARMTH, "Chaleur"},
    {StrId::QS_TOGGLE_LIGHT, "LUMIÈRE"},
    {StrId::QS_TOGGLE_SWIPE, "GLISSER"},
    {StrId::QS_TOGGLE_CHOICES, "CHOIX"},
    {StrId::QS_TOGGLE_SLEEP, "METTRE EN VEILLE"},

    // ── Écran des options ───────────────────────────────────────────────────────
    {StrId::SET_TITLE, "Options"},
    {StrId::SET_STORY_FONT, "Police du texte"},
    {StrId::SET_CHOICE_FONT, "Police des choix"},
    {StrId::SET_MARGIN, "Marges"},
    {StrId::SET_FULL_REFRESH, "Rafraîchir"},
    {StrId::SET_SLEEP_SAVE, "Veille auto"},
    {StrId::SET_OVERRIDE_FONT, "Imposer ma police"},
    {StrId::SET_SWITCH_FIRMWARE, "Changer de firmware"},
    {StrId::SET_SD_FIRMWARE_UPDATE, "Mise à jour (SD)"},
    {StrId::SET_FIRMWARE, "Version"},
    {StrId::SET_LANGUAGE, "Langue"},
    {StrId::VAL_DEFAULT, "Par défaut"},
    {StrId::VAL_ON, "Activé"},
    {StrId::VAL_OFF, "Désactivé"},
    {StrId::VAL_NEVER, "Jamais"},
    {StrId::VAL_OTHER_SLOT, "Autre partition"},
    {StrId::VAL_MARGIN_TIGHT, "8 px (étroites)"},
    {StrId::VAL_MARGIN_NORMAL, "16 px (normales)"},
    {StrId::VAL_MARGIN_WIDE, "24 px (larges)"},
    {StrId::VAL_MARGIN_EXTRA_WIDE, "32 px (très larges)"},
    {StrId::VAL_REFRESH_EVERY_FMT, "Tous les %u écrans"},
    {StrId::VAL_SLEEP_1MIN, "1 minute"},
    {StrId::VAL_SLEEP_2MIN, "2 minutes"},
    {StrId::VAL_SLEEP_5MIN, "5 minutes"},

    // ── Bibliothèque ────────────────────────────────────────────────────────────
    {StrId::LIB_BADGE_LOADED, "[EN COURS]"},
    {StrId::LIB_EMPTY_1, "Aucun contenu trouvé."},
    {StrId::LIB_EMPTY_2, "Copiez des fichiers .bin ou .epub"},
    {StrId::LIB_EMPTY_3, "dans stories/ ou books/ sur la carte SD."},
    {StrId::LIB_NO_SD_1, "Carte SD non détectée."},
    {StrId::LIB_NO_SD_2, "Vérifiez que la carte est insérée"},
    {StrId::LIB_NO_SD_3, "et formatée en FAT32 (pas en exFAT)."},
    {StrId::LIB_RESUMING_BOOK, "Reprise du livre..."},
    {StrId::LIB_OPENING_BOOK, "Ouverture du livre..."},
    {StrId::LIB_RESUMING_STORY, "Reprise de l'histoire..."},
    {StrId::LIB_LOADING_STORY, "Chargement..."},
    // Short on purpose: HeaderWidget truncates at ~300 px, keep the count.
    {StrId::LIB_FULL_FMT, "Liste pleine (%d)"},

    // ── Erreurs de démarrage / chargement (main.cpp) ────────────────────────────
    {StrId::ERR_SYSTEM_TITLE, "Erreur système eenk"},
    {StrId::ERR_SD_TITLE, "Erreur SD"},
    {StrId::ERR_BOOK_TITLE, "Erreur de livre"},
    {StrId::ERR_SD_MOUNT_BACK, "Impossible de lire la carte SD.\n\nAppuyez sur RETOUR pour revenir au menu."},
    {StrId::ERR_NO_BOOK_BACK, "Aucun livre sélectionné.\n\nAppuyez sur RETOUR pour revenir au menu."},
    {StrId::ERR_OPEN_BOOK_BACK, "Impossible d'ouvrir le livre.\n\nAppuyez sur RETOUR pour revenir au menu."},
    {StrId::ERR_SD_UNSUPPORTED, "Carte SD non prise en charge par cette version."},
    {StrId::ERR_STORY_NOT_FOUND_FMT, "Histoire introuvable" EENK_FR_NBSP ": %s"},
    {StrId::ERR_NO_STORY_SELECTED, "Aucune histoire sélectionnée. Revenez au menu."},
    {StrId::ERR_STORY_READ, "Impossible de lire l'histoire, ou fichier vide."},
    {StrId::ERR_STORY_TOO_LARGE_FMT, "Histoire trop volumineuse" EENK_FR_NBSP "! Taille maximale" EENK_FR_NBSP ": %.2f" EENK_FR_NBSP "Mo."},
    {StrId::ERR_STORY_INVALID, "Histoire illisible (métadonnées absentes ou invalides)."},
    {StrId::ERR_STORY_STREAM, "Échec de la copie de l'histoire en mémoire flash"},
    {StrId::ERR_STORY_NO_CACHE, "Partition de cache absente et histoire trop volumineuse pour la RAM."},
    {StrId::ERR_NO_BIN_STORIES, "Aucune histoire .bin dans le dossier /stories/"},
    {StrId::ERR_NO_SD, "Carte SD absente ou illisible"},
    {StrId::ERR_NO_STORY, "Aucune histoire disponible."},
    {StrId::ERR_REBOOT_HINT, "\n\nAppuyez sur un bouton pour revenir au menu."},

    // ── Moteur d'histoire (engine/) ─────────────────────────────────────────────
    {StrId::STORY_THE_END, "Fin"},
    {StrId::STORY_MENU_TITLE, "Menu"},
    {StrId::STORY_MENU_SAVE_EXIT, "Enregistrer et quitter"},
    {StrId::STORY_MENU_REWIND_LAST, "Revenir au dernier point de sauvegarde"},
    {StrId::STORY_MENU_REWIND_TO, "Revenir à..."},
    {StrId::STORY_MENU_RESTART, "Recommencer l'histoire"},
    {StrId::STORY_MENU_SWITCH_TO_FMT, "Basculer vers %s"},
    {StrId::STORY_MENU_SWITCH_FW, "Changer de firmware"},
    {StrId::SAVE_FAILED_TITLE, "Échec de la sauvegarde"},
    {StrId::SAVE_FAILED_LOW_MEM_RESTART, "Mémoire insuffisante pour sauvegarder.\nRedémarrez l'appareil rapidement."},
    {StrId::SAVE_FAILED_LOW_MEM, "Impossible de sauvegarder.\nMémoire insuffisante."},
    {StrId::SAVE_FAILED_SWITCH_CANCELLED, "Impossible de sauvegarder.\nChangement annulé."},
    {StrId::STORY_ERROR_TITLE, "Erreur d'histoire"},
    {StrId::STORY_ERROR_INTRO, "Une erreur s'est produite dans l'histoire" EENK_FR_NBSP ":\n\n"},
    {StrId::STORY_ERROR_UNKNOWN, "Erreur d'exécution inconnue"},
    {StrId::STORY_ERROR_ASK_REWIND, "\n\nRevenir au dernier point de sauvegarde" EENK_FR_NBSP "?"},
    {StrId::STORY_ERROR_ASK_RESTART, "\n\nRecommencer l'histoire" EENK_FR_NBSP "?"},
    {StrId::CONFIRM_REWIND_TITLE, "Revenir en arrière"},
    {StrId::CONFIRM_REWIND_LAST_MSG, "Revenir au dernier point de sauvegarde" EENK_FR_NBSP "?\n\nLa progression actuelle sera perdue."},
    {StrId::CONFIRM_REWIND_TO_FMT, "Revenir à «" EENK_FR_NBSP "%s" EENK_FR_NBSP "»" EENK_FR_NBSP "?\n\nLa progression après ce point sera perdue."},
    {StrId::CONFIRM_RESTART_TITLE, "Recommencer"},
    {StrId::CONFIRM_RESTART_MSG, "Voulez-vous vraiment recommencer" EENK_FR_NBSP "?\n\nToute la progression sera perdue."},
    {StrId::SWITCH_SAVE_BOOT_FMT, "Sauvegarder et démarrer %s" EENK_FR_NBSP "?\n\nL'appareil va redémarrer."},
    {StrId::SWITCH_SAVE_BOOT_OTHER, "Sauvegarder et démarrer l'autre partition OTA" EENK_FR_NBSP "?\n\nL'appareil va redémarrer."},
    {StrId::SWITCH_FAILED_CORRUPT_OR_OTA, "L'autre firmware est corrompu ou\nle changement OTA a échoué."},

    // ── Liseuse EPUB (book/) ────────────────────────────────────────────────────
    {StrId::BOOK_MENU_TITLE, "Menu du livre"},
    {StrId::BOOK_TOC, "Table des matières"},
    {StrId::BOOK_EXIT_TO_LIBRARY, "Retour à la bibliothèque"},
    {StrId::BOOK_RESUME, "Reprendre la lecture"},
    {StrId::BOOK_CHAPTER_FMT, "Chapitre %u"},
    {StrId::BOOK_FALLBACK_TITLE, "Livre"},
    {StrId::BOOK_UNTITLED, "Sans titre"},
    {StrId::BOOK_PAGE_SUFFIX_FMT, " - p. %u/%u (%d" EENK_FR_NBSP "%%)"},
    {StrId::BOOK_EXIT_TITLE, "Quitter la lecture"},
    {StrId::BOOK_EXIT_MSG, "Voulez-vous revenir au menu" EENK_FR_NBSP "?"},

    // ── Changement / mise à jour du firmware (fwupdate/) ────────────────────────
    {StrId::FW_SWITCH_ASK_TITLE, "Changer de firmware" EENK_FR_NBSP "?"},
    {StrId::FW_SWITCH_FAILED_TITLE, "Échec du changement"},
    {StrId::FW_SWITCHING_TITLE, "Changement de firmware"},
    {StrId::FW_RESTARTING, "Redémarrage..."},
    {StrId::FW_NO_VALID_OTHER, "Aucun firmware valide dans l'autre partition OTA."},
    {StrId::FW_BOOT_FMT, "Démarrer %s" EENK_FR_NBSP "?\n\nL'appareil va redémarrer."},
    {StrId::FW_BOOT_OTHER, "Démarrer le firmware de l'autre partition OTA" EENK_FR_NBSP "?\n\nL'appareil va redémarrer."},
    {StrId::FW_CORRUPT_REFLASH, "L'autre firmware est corrompu.\nReflashez-le depuis la carte SD."},
    {StrId::FW_CORRUPT_SELECT_BIN, "L'autre firmware est corrompu.\nChoisissez un fichier .bin à flasher."},
    {StrId::FW_OTA_SWITCH_ERROR, "Impossible de modifier la partition de démarrage."},
    {StrId::FW_RECOVERY_TITLE, "Mode de secours"},
    {StrId::FW_SD_UPDATE_TITLE, "Mise à jour depuis la SD"},
    {StrId::FW_SD_NOT_MOUNTED, "Carte SD non détectée.\n\nVérifiez que la carte est insérée\net formatée en FAT32 (pas en exFAT)."},
    {StrId::FW_NO_BIN_FOUND, "Aucun fichier .bin trouvé.\n\nPlacez un firmware .bin n'importe où sur la carte SD."},
    {StrId::FW_SWITCH_INSTANT_FMT, "Basculer vers %s (immédiat)"},
    {StrId::FW_OTHER_SLOT, "l'autre partition"},
    {StrId::FW_CACHED_SUFFIX, " [en cache]"},
    {StrId::FW_SELECT_TITLE, "Choisir un firmware"},
    {StrId::FW_VALIDATING, "Vérification..."},
    {StrId::FW_UPDATING, "Mise à jour..."},
    {StrId::FW_UPDATE_FAILED_TITLE, "Échec de la mise à jour"},
    {StrId::FW_ALREADY_CACHED, "\n\nDéjà présent dans l'autre partition OTA.\nBasculer sans reflasher" EENK_FR_NBSP "?"},
    {StrId::FW_UPDATE_ASK_TITLE, "Mettre à jour" EENK_FR_NBSP "?"},
    {StrId::FW_DO_NOT_POWER_OFF, "\n\nN'éteignez pas l'appareil pendant la mise à jour."},
    {StrId::FW_UPDATE_COMPLETE_TITLE, "Mise à jour terminée"},
    {StrId::FW_ERR_OPEN, "Impossible d'ouvrir le fichier"},
    {StrId::FW_ERR_INVALID, "Fichier firmware invalide"},
    {StrId::FW_ERR_TOO_LARGE, "Firmware trop gros pour la partition"},
    {StrId::FW_ERR_TOO_SMALL, "Fichier firmware trop petit"},
    {StrId::FW_ERR_WRONG_DEVICE, "Ce firmware est destiné à un autre appareil"},
    {StrId::FW_ERR_WRITE, "Échec de l'écriture du firmware"},

    // ── Moteur Z-machine ────────────────────────────────────────────────────────
    {StrId::Z_TAB_MOVE, "BOUGER"},
    {StrId::Z_TAB_ACTIONS, "ACT."},
    {StrId::Z_TAB_WORDS, "MOTS"},
    {StrId::Z_TAB_HISTORY, "HIST."},
    {StrId::Z_PROMPT_PLACEHOLDER, "> Touchez ou saisissez..."},
    {StrId::Z_CHAR_PROMPT, "Appuyez sur une touche"},
    {StrId::Z_BTN_CONTINUE, "CONTINUER"},
    {StrId::Z_KB_PROMPT, "Saisir une commande"},
    {StrId::Z_KB_OK, "OK"},
    {StrId::Z_MENU_UNDO, "Annuler le dernier tour"},
    {StrId::Z_MENU_SCORE_TURNS_FMT, "Score %d · %d tours"},
    {StrId::Z_NOTE_UNDID, "[Dernier tour annulé.]"},
    {StrId::Z_NOTE_RESUMED, "[Partie reprise.]"},
    {StrId::Z_STORY_ENDED, "[Histoire terminée.]"},
};
// clang-format on

constexpr I18n::detail::Table kTable = I18n::detail::buildTable(kEntries);
static_assert(I18n::detail::noDuplicates(kEntries), "duplicate string id");

} // namespace

const I18n::detail::Table &I18n::detail::tableFr() { return kTable; }
