#include "EenkZLexicon.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace eenk {
namespace {

// ── UTF-8 Latin Helpers (Freestanding, Zero Locale Dependency) ───────────────

inline uint32_t decodeUtf8(const char* s, size_t len, size_t& pos) {
  if (pos >= len) return 0;
  uint8_t b0 = static_cast<uint8_t>(s[pos++]);
  if (b0 < 0x80u) return b0;
  if ((b0 & 0xE0u) == 0xC0u && pos < len) {
    uint8_t b1 = static_cast<uint8_t>(s[pos]);
    if ((b1 & 0xC0u) == 0x80u) {
      ++pos;
      return ((static_cast<uint32_t>(b0 & 0x1Fu)) << 6) | (b1 & 0x3Fu);
    }
  } else if ((b0 & 0xF0u) == 0xE0u && pos + 1 < len) {
    uint8_t b1 = static_cast<uint8_t>(s[pos]);
    uint8_t b2 = static_cast<uint8_t>(s[pos + 1]);
    if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
      pos += 2;
      return ((static_cast<uint32_t>(b0 & 0x0Fu)) << 12) |
             ((static_cast<uint32_t>(b1 & 0x3Fu)) << 6) | (b2 & 0x3Fu);
    }
  } else if ((b0 & 0xF8u) == 0xF0u && pos + 2 < len) {
    uint8_t b1 = static_cast<uint8_t>(s[pos]);
    uint8_t b2 = static_cast<uint8_t>(s[pos + 1]);
    uint8_t b3 = static_cast<uint8_t>(s[pos + 2]);
    if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u && (b3 & 0xC0u) == 0x80u) {
      pos += 3;
      return ((static_cast<uint32_t>(b0 & 0x07u)) << 18) |
             ((static_cast<uint32_t>(b1 & 0x3Fu)) << 12) |
             ((static_cast<uint32_t>(b2 & 0x3Fu)) << 6) | (b3 & 0x3Fu);
    }
  }
  return b0;
}

inline uint32_t fnv1a32(const char* s, size_t len) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < len; ++i) {
    h ^= static_cast<uint8_t>(s[i]);
    h *= 16777619u;
  }
  return h;
}

void appendUtf8(uint32_t cp, std::string& out) {
  if (cp < 0x80u) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800u) {
    out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  } else if (cp < 0x10000u) {
    out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  }
}

bool isLatinWordChar(uint32_t cp) {
  if ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9')) {
    return true;
  }
  if ((cp >= 0x00C0u && cp <= 0x00D6u) || (cp >= 0x00D8u && cp <= 0x00F6u) ||
      (cp >= 0x00F8u && cp <= 0x017Fu)) {
    return true;
  }
  return false;
}

uint32_t toLowerCp(uint32_t cp) {
  if (cp >= 'A' && cp <= 'Z') return cp + 32u;
  if ((cp >= 0x00C0u && cp <= 0x00D6u) || (cp >= 0x00D8u && cp <= 0x00DEu)) return cp + 32u;
  if (cp == 0x0152u) return 0x0153u;  // Œ -> œ
  if (cp == 0x0178u) return 0x00FFu;  // Ÿ -> ÿ
  return cp;
}

void appendFoldedAscii(uint32_t cp, std::string& out) {
  cp = toLowerCp(cp);
  if (cp < 0x80u) {
    out.push_back(static_cast<char>(cp));
    return;
  }
  switch (cp) {
    case 0x00E0u: case 0x00E1u: case 0x00E2u: case 0x00E3u: case 0x00E4u: case 0x00E5u:
      out.push_back('a'); break;
    case 0x00E7u:
      out.push_back('c'); break;
    case 0x00E8u: case 0x00E9u: case 0x00EAu: case 0x00EBu:
      out.push_back('e'); break;
    case 0x00ECu: case 0x00EDu: case 0x00EEu: case 0x00EFu:
      out.push_back('i'); break;
    case 0x00F1u:
      out.push_back('n'); break;
    case 0x00F2u: case 0x00F3u: case 0x00F4u: case 0x00F5u: case 0x00F6u: case 0x00F8u:
      out.push_back('o'); break;
    case 0x00F9u: case 0x00FAu: case 0x00FBu: case 0x00FCu:
      out.push_back('u'); break;
    case 0x00FDu: case 0x00FFu:
      out.push_back('y'); break;
    case 0x00DFu:
      out.append("ss"); break;
    case 0x0153u:
      out.append("oe"); break;
    case 0x00E6u:
      out.append("ae"); break;
    case 0x2018u: case 0x2019u:
      out.push_back('\''); break;
    default:
      break;
  }
}

std::string toLowerUtf8(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  size_t pos = 0;
  while (pos < s.size()) {
    appendUtf8(toLowerCp(decodeUtf8(s.data(), s.size(), pos)), out);
  }
  return out;
}

std::string trimLowerUtf8(const std::string& s) {
  size_t a = 0;
  while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  size_t b = s.size();
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return toLowerUtf8(s.substr(a, b - a));
}

size_t utf8CharCount(const std::string& s) {
  size_t cnt = 0;
  size_t pos = 0;
  while (pos < s.size()) {
    (void)decodeUtf8(s.data(), s.size(), pos);
    ++cnt;
  }
  return cnt;
}

bool startsWithFolded(const std::string& hay, const std::string& prefixFolded) {
  if (prefixFolded.empty()) return false;
  std::string hf = ZLexicon::foldAsciiLower(hay);
  if (prefixFolded.size() > hf.size()) return false;
  return std::memcmp(hf.data(), prefixFolded.data(), prefixFolded.size()) == 0;
}

// Compact packed-string table lookup (zero pointer arrays in .rodata!).
// Delimiter is ' ' for single-word tables and '|' for multi-word phrase tables.
__attribute__((noinline))
bool inDelimList(const std::string& needle, const char* list, char delim) {
  if (!list || needle.empty()) return false;
  const size_t nlen = needle.size();
  const char* p = list;
  while (*p) {
    while (*p == delim) ++p;
    if (!*p) break;
    const char* s = p;
    while (*p && *p != delim) ++p;
    if (static_cast<size_t>(p - s) == nlen && std::memcmp(s, needle.data(), nlen) == 0) {
      return true;
    }
  }
  return false;
}

bool anySubstrInPipeList(const std::string& hay, const char* pipeList) {
  if (!pipeList || hay.empty()) return false;
  const char* p = pipeList;
  while (*p) {
    while (*p == '|') ++p;
    if (!*p) break;
    const char* s = p;
    while (*p && *p != '|') ++p;
    const size_t len = static_cast<size_t>(p - s);
    if (len > 0 && hay.find(s, 0, len) != std::string::npos) return true;
  }
  return false;
}

bool phraseKnownToStory(const ZMachine& vm, const char* phrase, size_t len) {
  if (!phrase || len == 0) return false;
  size_t i = 0;
  bool any = false;
  while (i < len) {
    while (i < len && phrase[i] == ' ') ++i;
    if (i >= len) break;
    size_t s = i;
    while (i < len && phrase[i] != ' ') ++i;
    any = true;
    if (vm.lookupDictionaryWord(phrase + s, i - s) == 0) return false;
  }
  return any;
}

std::string pickFirstKnownPipe(const ZMachine& vm, const char* pipeList) {
  if (!pipeList) return {};
  const char* first = nullptr;
  size_t firstLen = 0;
  const char* p = pipeList;
  while (*p) {
    while (*p == '|') ++p;
    if (!*p) break;
    const char* s = p;
    while (*p && *p != '|') ++p;
    const size_t len = static_cast<size_t>(p - s);
    if (!first) { first = s; firstLen = len; }
    if (phraseKnownToStory(vm, s, len)) return std::string(s, len);
  }
  return first ? std::string(first, firstLen) : std::string();
}

// ── Packed Per-Language Tables (ASCII-folded lowercase; zero pointer bloat) ──

static constexpr char kStopEn[] =
    "a an the and or but if in on at to of for by with from into onto over under "
    "about above below through between around before after is are was were be been "
    "being am have has had do does did will would could should may might must can "
    "not no yes it its this that these those you your yours i me my we us our he "
    "him his she her hers they them their who what which where when why how there "
    "here then than so as very just only also still now too some any each more "
    "most much many other another such one two three out off up down all both few "
    "own same back away way see seems looks like well while until upon inside "
    "outside behind beside near next along across toward towards against without "
    "within during nothing something everything anything someone everyone done "
    "okay ok taken dropped opened closed cant cannot dont doesnt isnt arent wont "
    "youre theres thats hes shes theyre ive youve score moves turns points total "
    "possible rank version release serial copyright infocom rights reserved";

static constexpr char kStopFr[] =
    "a au aux le la les un une des du de ce cet cette ces mon ma mes ton ta tes "
    "son sa ses notre nos votre vos leur leurs je tu il elle on nous vous ils "
    "elles me te se lui moi toi eux qui que quoi dont ou ca cela ceci celui celle "
    "ceux rien tout tous toute toutes autre autres meme memes quelque quelques "
    "quel quelle quels quelles aucun aucune chaque plusieurs certain certaine "
    "personne chose et mais donc or ni car si en dans sur sous par pour avec sans "
    "vers chez entre contre depuis pendant avant apres devant derriere pres loin "
    "ici jusqu jusque malgre selon parmi hors plus moins tres bien mal peu trop "
    "assez beaucoup aussi encore deja toujours jamais ne pas point comme quand "
    "comment pourquoi alors puis ensuite enfin ainsi pourtant cependant toutefois "
    "plutot oui non ok voila voici est sont etes etait etaient etre suis es "
    "sommes avez ai as avons ont avoir avait avaient fait faire faites faut peut "
    "peux pouvez pouvoir veut veux voulez doit dois devez va vais allez vont "
    "aller voit vois voyez voir dit dis dites dire semble trouve reste rend cote "
    "bout part fois heure heures temps moment deux trois quatre cinq premier "
    "premiere dernier derniere petit petite grand grande bon bonne vieux vieille "
    "nouveau nouvelle seul seule plein pleine ouvert ouverte ferme fermee pose "
    "posee poses posees score coups tours points total version release serial "
    "inform library copyright tapez info aide jeu in";

static constexpr char kStopEs[] =
    "el la los las un una unos unas al del de en con por para sin sobre bajo "
    "entre hacia desde hasta tras ante segun contra y e o u pero sino ni que si "
    "no como cuando donde quien cual porque yo tu ella usted nosotros vosotros "
    "ellos ellas me te se nos os le les lo mi mis tus su sus nuestro vuestro este "
    "esta estos estas ese esa esos esas aquel aquella esto eso aquello todo toda "
    "todos todas nada algo alguien nadie otro otra mismo misma algun alguna "
    "ningun ninguna muy mas menos bien mal aqui alli alla ahora antes despues "
    "siempre nunca tambien tampoco ya aun todavia solo casi poco mucho es son "
    "estan era eran fue ser estar hay tiene tienen tengo tienes puede puedes "
    "hacer hecho dos tres vez veces ok puntuacion turnos version release serial "
    "inform copyright ayuda";

static constexpr char kStopDe[] =
    "der die das den dem des ein eine einen einem einer eines und oder aber doch "
    "denn weil dass wenn als wie ob in im an am auf aus bei beim mit nach seit "
    "von vom zu zum zur fuer durch gegen ohne um ueber unter vor hinter neben "
    "zwischen ich du er sie es wir ihr mich dich sich uns euch mir dir ihm ihnen "
    "mein dein sein unser euer dieser diese dieses jener jeder alle alles nichts "
    "etwas jemand niemand kein keine keinen nicht nein ja noch schon nur auch "
    "sehr mehr viel wenig hier dort da nun jetzt dann immer nie oft so wo was wer "
    "warum wann ist sind war waren bin bist hat haben hatte wird werden kann "
    "kannst muss musst will willst soll darf gibt geht steht liegt sieht zwei "
    "drei ok punkte zuege version release serial inform copyright hilfe";

static constexpr char kStopIt[] =
    "il lo la i gli le un uno una del dello della dei degli delle al allo alla ai "
    "agli alle dal dallo dalla nel nello nella nei negli nelle sul sullo sulla di "
    "a da in con su per tra fra e ed o ma pero anche se che chi cui dove quando "
    "come perche non no si io tu lui lei noi voi loro mi ti ci vi ne mio mia tuo "
    "tua suo sua nostro vostro questo questa questi queste quello quella quelli "
    "quelle tutto tutta tutti tutte niente nulla qualcosa qualcuno nessuno altro "
    "altra stesso molto poco piu meno qui qua li ora adesso poi prima dopo sempre "
    "mai gia ancora solo bene male sono sei siamo siete era erano essere ha hanno "
    "ho hai abbiamo avete avere puo puoi fare fatto due tre volta ok punti mosse "
    "versione release serial inform copyright aiuto";

static constexpr char kDirsEn[] =
    "n s e w ne nw se sw u d north south east west northeast northwest southeast "
    "southwest up down in out enter exit";
static constexpr char kDirsFr[] =
    "n s e o w ne no nw se so sw h b u d nord sud est ouest nord-est nord-ouest "
    "sud-est sud-ouest nordest nordouest sudest sudouest haut bas monter "
    "descendre entrer sortir dedans dehors";
static constexpr char kDirsEs[] =
    "n s e o w ne no nw se so sw ar ab u d norte sur este oeste noreste noroeste "
    "sureste suroeste arriba abajo subir bajar entrar salir dentro fuera";
static constexpr char kDirsDe[] =
    "n s o w e no nw ne so sw se h u d norden sueden osten westen nordosten "
    "nordwesten suedosten suedwesten hoch runter oben unten rauf hinauf hinab "
    "rein raus hinein hinaus";
static constexpr char kDirsIt[] =
    "n s e o w ne no nw se so sw su giu u d nord sud est ovest nordest nordovest "
    "sudest sudovest alto basso sali scendi entra esci dentro fuori";

struct CompassSlotSpec {
  const char* label;
  const char* cands;  // pipe-separated candidates probed in order
};

struct LanguagePack {
  ZStoryLanguage lang;
  const char* code;
  const char* yesWord;
  const char* noWord;
  const char* lookCands;
  const char* quickStarters;  // pipe-separated
  const char* coreVerbs;      // pipe-separated
  const char* extraVerbs;     // pipe-separated
  const char* preps;          // pipe-separated
  const char* failPhrases;    // pipe-separated (ASCII-folded)
  const char* stopWords;      // space-separated (ASCII-folded)
  const char* dirWords;       // space-separated (ASCII-folded)
  CompassSlotSpec moveSlots[16];
};

static const LanguagePack kLangPacks[5] = {
    // English (exact match with verified 350/350 Zork I & 9:05 palettes)
    {
        ZStoryLanguage::English, "en", "yes", "no",
        "look|l",
        "take|open|drop|put",
        "examine|close|read|move|turn on|turn off|attack|turn|unlock|push|give|light",
        "pull|tie|dig|ring|wave|rub|climb|press|wear|eat|drink|lock|untie|talk|ask|tell|"
        "say|search|touch|knock|fill|pour|burn|break|cut|inflate|deflate|wind|raise|lower|"
        "launch|board|go|exit|enter|pray|listen|smell|throw|kill|hello|remove|stand|sit|answer|"
        "switch on|switch off|take|open|drop|put",
        "in|on|with|to|about|from|under|at|all",
        "you can't|cannot|too heavy|too dark|don't see|can't see|don't have|aren't holding|"
        "not holding|isn't here|no such|doesn't work|nothing happens|won't budge|already have|"
        "i don't know|you don't know|you're not|can't fit",
        kStopEn, kDirsEn,
        {
            {"NW", "nw|northwest"}, {"N", "n|north"},
            {"NE", "ne|northeast"}, {"UP", "up|u"},
            {"W", "w|west"},        {"LOOK", "look|l"},
            {"E", "e|east"},        {"DOWN", "down|d"},
            {"SW", "sw|southwest"}, {"S", "s|south"},
            {"SE", "se|southeast"}, {"IN", "in|enter"},
            {"INV", "i|inv|inventory"}, {"WAIT", "wait|z"},
            {"AGAIN", "g|again"},   {"OUT", "out|exit"},
        },
    },
    // French (all Page 1 verbs <= 8 chars for zero ellipsis on X4 Pro Ubuntu 10 Bold)
    {
        ZStoryLanguage::French, "fr", "oui", "non",
        "regarder|r|voir|l",
        "prendre|ouvrir|poser|mettre|examiner",
        "examiner|fermer|lire|pousser|allumer|éteindre|attaquer|tourner|fouiller|tirer|donner|parler",
        "aller|écouter|sentir|toucher|porter|enlever|manger|boire|jeter|casser|couper|attacher|"
        "détacher|frapper|grimper|monter|descendre|entrer|sortir|lever|asseoir|prier|demander|"
        "dire|répondre|brûler|remplir|verser|frotter|secouer|creuser|déplacer|appuyer|sonner|"
        "saluer|verrouiller|déverrouiller|prendre|ouvrir|poser|mettre",
        "dans|sur|avec|à|de|au|sous|vers|tout",
        "vous ne pouvez pas|impossible|trop lourd|trop sombre|trop difficile|vous ne voyez|"
        "vous n'avez pas|n'est pas ici|ne sert a rien|rien ne se passe|je ne comprends|"
        "vous n'arrivez pas|vous n'arriverez pas|deja|aucun|n'existe pas",
        kStopFr, kDirsFr,
        {
            {"NO", "no|nord-ouest|nw"}, {"N", "n|nord"},
            {"NE", "ne|nord-est"},      {"HAUT", "haut|h|monter|u"},
            {"O", "o|ouest|w"},         {"VOIR", "regarder|r|voir|l"},
            {"E", "e|est"},             {"BAS", "bas|b|descendre|d"},
            {"SO", "so|sud-ouest|sw"},  {"S", "s|sud"},
            {"SE", "se|sud-est"},       {"ENTRER", "entrer|dedans|in"},
            {"INV", "i|inv|inventaire"}, {"ATT.", "z|attendre"},
            {"ENCORE", "g|encore"},     {"SORTIR", "sortir|dehors|out"},
        },
    },
    // Spanish
    {
        ZStoryLanguage::Spanish, "es", "si", "no",
        "mirar|m|l",
        "coger|abrir|dejar|poner|examinar",
        "examinar|cerrar|leer|empujar|encender|apagar|atacar|girar|tirar|dar|hablar|buscar",
        "ir|escuchar|oler|tocar|vestir|quitar|comer|beber|lanzar|romper|cortar|atar|golpear|"
        "trepar|subir|bajar|entrar|salir|levantar|sentar|rezar|preguntar|decir|quemar|llenar|"
        "vaciar|frotar|cavar|mover|pulsar|coger|abrir|dejar|poner",
        "en|con|a|de|sobre|bajo|hacia|todo",
        "no puedes|no puedo|demasiado pesado|demasiado oscuro|no ves|no tienes|no esta aqui|"
        "no pasa nada|no entiendo",
        kStopEs, kDirsEs,
        {
            {"NO", "no|noroeste|nw"},   {"N", "n|norte"},
            {"NE", "ne|noreste"},       {"SUBIR", "arriba|subir|ar|u"},
            {"O", "o|oeste|w"},         {"MIRAR", "mirar|m|l"},
            {"E", "e|este"},            {"BAJAR", "abajo|bajar|ab|d"},
            {"SO", "so|suroeste|sw"},   {"S", "s|sur"},
            {"SE", "se|sureste"},       {"ENTRAR", "entrar|dentro|in"},
            {"INV", "i|inv|inventario"}, {"ESP.", "z|esperar"},
            {"OTRA", "g|otra"},         {"SALIR", "salir|fuera|out"},
        },
    },
    // German
    {
        ZStoryLanguage::German, "de", "ja", "nein",
        "schau|schaue|sieh|l",
        "nimm|oeffne|lege|stecke|nehmen|untersuche",
        "untersuche|schliesse|lies|druecke|schalte|greife|drehe|ziehe|gib|sprich|durchsuche|oeffne",
        "gehe|hoere|rieche|beruehre|trage|iss|trinke|wirf|zerbrich|schneide|binde|klettere|frage|"
        "sage|verbrenne|fuelle|reibe|grabe|bewege|sperre|stecke|nimm|nehmen|lege",
        "in|auf|mit|an|zu|unter|aus|alles",
        "kannst du nicht|unmoeglich|zu schwer|zu dunkel|siehst hier kein|hast kein|"
        "nichts passiert|verstehe nicht",
        kStopDe, kDirsDe,
        {
            {"NW", "nw|nordwesten"},    {"N", "n|norden"},
            {"NO", "no|nordosten|ne"},  {"HOCH", "hoch|h|rauf|oben"},
            {"W", "w|westen"},          {"SCHAU", "schau|schaue|sieh|l"},
            {"O", "o|osten|e"},         {"RUNTER", "runter|u|unten|hinab"},
            {"SW", "sw|suedwesten"},    {"S", "s|sueden"},
            {"SO", "so|suedosten|se"},  {"REIN", "rein|hinein|in"},
            {"INV", "i|inv|inventar"},  {"WART.", "z|warte|warten"},
            {"NOCHM", "g|nochmal"},     {"RAUS", "raus|hinaus|out"},
        },
    },
    // Italian
    {
        ZStoryLanguage::Italian, "it", "si", "no",
        "guarda|l",
        "prendi|apri|posa|metti|esamina",
        "esamina|chiudi|leggi|spingi|accendi|spegni|attacca|gira|tira|dai|parla|cerca",
        "vai|ascolta|annusa|tocca|indossa|togli|mangia|bevi|lancia|rompi|taglia|lega|colpisci|"
        "arrampica|sali|scendi|entra|esci|alza|siedi|chiedi|di|brucia|riempi|svuota|strofina|"
        "scava|muovi|premi|prendi|apri|posa|metti",
        "in|su|con|a|di|sotto|da|tutto",
        "non puoi|impossibile|troppo pesante|troppo buio|non vedi|non hai|non succede nulla|"
        "non capisco",
        kStopIt, kDirsIt,
        {
            {"NO", "no|nordovest|nw"},  {"N", "n|nord"},
            {"NE", "ne|nordest"},       {"SU", "su|alto|sali|u"},
            {"O", "o|ovest|w"},         {"GUARDA", "guarda|l"},
            {"E", "e|est"},             {"GIU", "giu|basso|scendi|d"},
            {"SO", "so|sudovest|sw"},   {"S", "s|sud"},
            {"SE", "se|sudest"},        {"ENTRA", "entra|dentro|in"},
            {"INV", "i|inv|inventario"}, {"ASP.", "z|aspetta"},
            {"ANCORA", "g|ancora"},     {"ESCI", "esci|fuori|out"},
        },
    },
};

const LanguagePack& packFor(ZStoryLanguage lang) {
  size_t idx = static_cast<size_t>(lang);
  return kLangPacks[(idx < 5) ? idx : 0];
}

}  // namespace

// ── Static Helpers & Language Detection ──────────────────────────────────────

// Fast zero-allocation UTF-8 -> lowercase ASCII folding into a stack buffer.
size_t foldAsciiLowerInto(const char* s, size_t len, char* out, size_t cap) {
  size_t n = 0;
  size_t pos = 0;
  while (pos < len && n < cap) {
    uint8_t b0 = static_cast<uint8_t>(s[pos]);
    if (b0 < 0x80u) {
      out[n++] = (b0 >= 'A' && b0 <= 'Z') ? static_cast<char>(b0 + 32u) : static_cast<char>(b0);
      ++pos;
      continue;
    }
    uint32_t cp = toLowerCp(decodeUtf8(s, len, pos));
    if (cp < 0x80u) {
      out[n++] = static_cast<char>(cp);
      continue;
    }
    switch (cp) {
      case 0x00E0u: case 0x00E1u: case 0x00E2u: case 0x00E3u: case 0x00E4u: case 0x00E5u:
        out[n++] = 'a'; break;
      case 0x00E7u:
        out[n++] = 'c'; break;
      case 0x00E8u: case 0x00E9u: case 0x00EAu: case 0x00EBu:
        out[n++] = 'e'; break;
      case 0x00ECu: case 0x00EDu: case 0x00EEu: case 0x00EFu:
        out[n++] = 'i'; break;
      case 0x00F1u:
        out[n++] = 'n'; break;
      case 0x00F2u: case 0x00F3u: case 0x00F4u: case 0x00F5u: case 0x00F6u: case 0x00F8u:
        out[n++] = 'o'; break;
      case 0x00F9u: case 0x00FAu: case 0x00FBu: case 0x00FCu:
        out[n++] = 'u'; break;
      case 0x00FDu: case 0x00FFu:
        out[n++] = 'y'; break;
      case 0x00DFu:
        if (n + 2 <= cap) { out[n++] = 's'; out[n++] = 's'; }
        break;
      case 0x0153u:
        if (n + 2 <= cap) { out[n++] = 'o'; out[n++] = 'e'; }
        break;
      case 0x00E6u:
        if (n + 2 <= cap) { out[n++] = 'a'; out[n++] = 'e'; }
        break;
      case 0x2018u: case 0x2019u:
        out[n++] = '\''; break;
      default:
        break;
    }
  }
  return n;
}

std::string ZLexicon::foldAsciiLower(const std::string& s) {
  std::string out;
  out.resize(s.size());
  size_t n = 0;
  size_t pos = 0;
  const char* data = s.data();
  const size_t len = s.size();
  while (pos < len) {
    uint8_t b0 = static_cast<uint8_t>(data[pos]);
    if (b0 < 0x80u) {
      if (n >= out.size()) out.resize(n + 16);
      out[n++] = (b0 >= 'A' && b0 <= 'Z') ? static_cast<char>(b0 + 32u) : static_cast<char>(b0);
      ++pos;
      continue;
    }
    char tmp[4];
    size_t prevPos = pos;
    (void)decodeUtf8(data, len, pos);
    size_t k = foldAsciiLowerInto(data + prevPos, pos - prevPos, tmp, sizeof(tmp));
    if (n + k > out.size()) out.resize(n + k + 16);
    for (size_t i = 0; i < k; ++i) out[n++] = tmp[i];
  }
  out.resize(n);
  return out;
}

const char* ZLexicon::languageCode() const {
  return packFor(_language).code;
}

ZStoryLanguage ZLexicon::detectLanguage(const ZMachine& vm) {
  static constexpr const char* kSigs[5] = {
      "take open look examine north west south east climb inventory wait again yes drop put close with from under unlock",
      "prendre ouvrir regarder examiner nord ouest sud monter descendre sortir entrer inventaire attendre encore oui non poser mettre fermer avec dans",
      "coger abrir mirar examinar norte oeste sur subir bajar salir entrar inventario esperar dejar poner cerrar hablar hacia arriba abajo",
      "nimm nehmen oeffne oeffnen schau untersuche norden westen sueden osten hoch runter inventar warten nein lege schliesse mit ziehe druecke",
      "prendi apri guarda esamina nord ovest sud sali scendi esci entra inventario aspetta posa metti chiudi parla dentro fuori ancora",
  };

  auto score = [&](const char* list) -> int {
    int hits = 0;
    const char* p = list;
    while (*p) {
      while (*p == ' ') ++p;
      if (!*p) break;
      const char* s = p;
      while (*p && *p != ' ') ++p;
      if (vm.lookupDictionaryWord(s, static_cast<size_t>(p - s)) != 0) ++hits;
    }
    return hits;
  };

  int bestScore = score(kSigs[0]);
  int bestIdx = 0;
  for (int i = 1; i < 5; ++i) {
    int sc = score(kSigs[i]);
    if (sc > bestScore) {
      bestScore = sc;
      bestIdx = i;
    }
  }
  return (bestScore >= 3) ? static_cast<ZStoryLanguage>(bestIdx) : ZStoryLanguage::English;
}

void ZLexicon::clear() {
  _language = ZStoryLanguage::English;
  _movePalette.clear();
  _quickStarters.clear();
  _yesWord = "yes";
  _noWord = "no";
  _lookCommand = "look";

  _dictLoaded = false;
  _dictWords.clear();
  _coreActions.clear();
  _extraActions.clear();
  _prepositions.clear();
  _allValidVerbs.clear();
  _wordArena.clear();
  _nonInteractiveIndex.clear();
  _validVerbsIndex.clear();
  _currentLocKey.clear();
  _rooms.clear();
  _heldItems.clear();
  _contextEntries.clear();
  _recentContextWords.clear();
  _bigrams.clear();
  _commandHistory.clear();
  _historyEntries.clear();
  _pendingVerb.clear();
  _pendingPrimaryWords.clear();
  _pendingSecondaryWords.clear();
  _pendingWasInventory = false;
}

void ZLexicon::init(const ZMachine& vm) {
  clear();
  if (!vm.isLoaded()) return;

  _language = detectLanguage(vm);
  const LanguagePack& lp = packFor(_language);

  // Defer full dictionary decoding/sorting until autocomplete() actually needs fallback step 4
  // (shaves millions of RV32IM instructions off story open on ESP32-S3!).
  _dictLoaded = false;
  _dictWords.clear();

  // Build dictionary-validated MOVE palette
  _movePalette.reserve(16);
  for (int i = 0; i < 16; ++i) {
    const auto& spec = lp.moveSlots[i];
    _movePalette.push_back(ZCompassSlot{spec.label, pickFirstKnownPipe(vm, spec.cands)});
  }

  _yesWord = lp.yesWord;
  _noWord = lp.noWord;
  _lookCommand = pickFirstKnownPipe(vm, lp.lookCands);

  auto filterPipe = [&](const char* pipeList, std::vector<std::string>& out,
                        std::vector<std::string>* alsoInto, size_t maxCount) {
    const char* p = pipeList;
    while (*p && out.size() < maxCount) {
      while (*p == '|') ++p;
      if (!*p) break;
      const char* s = p;
      while (*p && *p != '|') ++p;
      const size_t len = static_cast<size_t>(p - s);
      if (phraseKnownToStory(vm, s, len)) {
        out.emplace_back(s, len);
        if (alsoInto) alsoInto->emplace_back(s, len);
      }
    }
  };

  filterPipe(lp.coreVerbs, _coreActions, &_allValidVerbs, 64);
  filterPipe(lp.extraVerbs, _extraActions, &_allValidVerbs, 128);
  filterPipe(lp.preps, _prepositions, nullptr, 16);
  filterPipe(lp.quickStarters, _quickStarters, nullptr, 4);

  for (const auto& cv : _coreActions) {
    if (_quickStarters.size() >= 4) break;
    bool dup = false;
    for (const auto& q : _quickStarters) {
      if (q == cv) { dup = true; break; }
    }
    if (!dup) _quickStarters.push_back(cv);
  }

  buildFastLookupTables();
}

void ZLexicon::buildFastLookupTables() {
  _wordArena.clear();
  _nonInteractiveIndex.clear();
  _validVerbsIndex.clear();
  _wordArena.reserve(2048);
  _nonInteractiveIndex.reserve(320);
  _validVerbsIndex.reserve(128);

  auto addWord = [&](std::vector<WordSlice>& idx, const char* s, size_t len) {
    if (!s || len == 0) return;
    char buf[64];
    size_t flen = foldAsciiLowerInto(s, len, buf, sizeof(buf));
    if (flen == 0 || _wordArena.size() + flen > 65500u) return;
    WordSlice ws{};
    ws.hash = fnv1a32(buf, flen);
    ws.off = static_cast<uint16_t>(_wordArena.size());
    ws.len = static_cast<uint16_t>(flen);
    _wordArena.append(buf, flen);
    idx.push_back(ws);
  };

  auto addDelim = [&](std::vector<WordSlice>& idx, const char* list, char delim) {
    if (!list) return;
    const char* p = list;
    while (*p) {
      while (*p == delim) ++p;
      if (!*p) break;
      const char* s = p;
      while (*p && *p != delim) ++p;
      addWord(idx, s, static_cast<size_t>(p - s));
    }
  };

  // 1. Valid verbs index (story-validated + language baseline verbs)
  for (const auto& v : _allValidVerbs) {
    addWord(_validVerbsIndex, v.data(), v.size());
  }
  const LanguagePack& lp = packFor(_language);
  if (_language == ZStoryLanguage::English) {
    addDelim(_validVerbsIndex,
             "get go walk run look save restore quit restart wait again undo brief verbose "
             "superbrief inventory take drop open close examine read put move turn attack "
             "kill hit unlock lock push pull press climb enter exit leave give eat drink "
             "light stand sit sleep wake jump swim help wear remove throw tie untie rub "
             "wave wind ring dig raise lower launch board pray inflate deflate",
             ' ');
  } else if (_language == ZStoryLanguage::French) {
    addDelim(_validVerbsIndex,
             "aller marcher courir regarder voir sauver sauvegarder charger quitter "
             "recommencer attendre encore annuler inventaire prendre poser ouvrir fermer "
             "examiner lire mettre deplacer tourner attaquer tuer frapper pousser tirer "
             "appuyer grimper entrer sortir donner manger boire allumer eteindre dormir "
             "sauter nager aider porter enlever jeter attacher detacher frotter creuser "
             "prier parler demander dire repondre ecouter sentir toucher casser couper "
             "bruler remplir verser fouiller",
             ' ');
  } else {
    addDelim(_validVerbsIndex, lp.coreVerbs, '|');
    addDelim(_validVerbsIndex, lp.extraVerbs, '|');
  }

  // 2. Unified non-interactive index (stopWords + dirWords + all valid verbs)
  _nonInteractiveIndex = _validVerbsIndex;
  addDelim(_nonInteractiveIndex, lp.stopWords, ' ');
  addDelim(_nonInteractiveIndex, lp.dirWords, ' ');

  auto sortIndex = [&](std::vector<WordSlice>& idx) {
    std::sort(idx.begin(), idx.end(), [&](const WordSlice& a, const WordSlice& b) {
      if (a.hash != b.hash) return a.hash < b.hash;
      if (a.len != b.len) return a.len < b.len;
      return std::memcmp(_wordArena.data() + a.off, _wordArena.data() + b.off, a.len) < 0;
    });
  };
  sortIndex(_validVerbsIndex);
  sortIndex(_nonInteractiveIndex);
}

bool ZLexicon::inWordIndex(const std::vector<WordSlice>& idx, const char* folded, size_t len) const {
  if (idx.empty() || !folded || len == 0) return false;
  const uint32_t h = fnv1a32(folded, len);
  size_t lo = 0;
  size_t hi = idx.size();
  while (lo < hi) {
    size_t mid = lo + ((hi - lo) >> 1);
    if (idx[mid].hash < h) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  while (lo < idx.size() && idx[lo].hash == h) {
    if (idx[lo].len == len &&
        std::memcmp(_wordArena.data() + idx[lo].off, folded, len) == 0) {
      return true;
    }
    ++lo;
  }
  return false;
}

bool ZLexicon::isNonInteractiveFolded(const char* folded, size_t len) const {
  if (len < 2) return true;
  return inWordIndex(_nonInteractiveIndex, folded, len);
}

std::string ZLexicon::normalizeToken(const std::string& raw) {
  if (raw.empty()) return {};
  uint32_t cps[64];
  size_t ncp = 0;
  size_t pos = 0;
  const char* data = raw.data();
  const size_t rlen = raw.size();
  while (pos < rlen && ncp < 64) {
    cps[ncp++] = decodeUtf8(data, rlen, pos);
  }

  size_t a = 0;
  size_t b = ncp;
  while (a < b && !isLatinWordChar(cps[a])) ++a;
  while (b > a && !isLatinWordChar(cps[b - 1])) --b;
  if (a >= b) return {};

  auto isApos = [](uint32_t cp) { return cp == '\'' || cp == 0x2019u; };

  // Strip trailing English possessive "'s" / "’s"
  if (b - a >= 3 && isApos(cps[b - 2]) && (cps[b - 1] == 's' || cps[b - 1] == 'S')) {
    b -= 2;
  }

  // Strip leading French / Italian elisions ("l'", "d'", "qu'", "dell'", ...) when tail >= 2 chars
  for (size_t i = a; i < b; ++i) {
    if (!isApos(cps[i])) continue;
    size_t prefLen = i - a;
    size_t tailLen = b - (i + 1);
    if (tailLen >= 2 && prefLen >= 1 && prefLen <= 4) {
      std::string pref;
      for (size_t k = a; k < i; ++k) appendFoldedAscii(cps[k], pref);
      if (inDelimList(pref, "l d s n c j m t qu un dell all nell sull dall", ' ')) {
        a = i + 1;
      }
    }
    break;
  }

  std::string out;
  out.reserve((b - a) + 4);
  for (size_t i = a; i < b; ++i) {
    uint32_t cp = cps[i];
    if (isLatinWordChar(cp)) {
      appendUtf8(toLowerCp(cp), out);
    } else if (cp == '-') {
      out.push_back('-');
    }
  }
  while (!out.empty() && out.front() == '-') out.erase(out.begin());
  while (!out.empty() && out.back() == '-') out.pop_back();
  return out;
}

bool ZLexicon::isStopWord(const std::string& cleanWord, ZStoryLanguage lang) {
  if (utf8CharCount(cleanWord) < 2) return true;
  std::string f = foldAsciiLower(cleanWord);
  if (f.size() < 2) return true;
  return inDelimList(f, packFor(lang).stopWords, ' ');
}

bool ZLexicon::isDirectionWord(const std::string& cleanWord, ZStoryLanguage lang) {
  return inDelimList(foldAsciiLower(cleanWord), packFor(lang).dirWords, ' ');
}

bool ZLexicon::isTrivialMoveCommand(const std::string& cmd, ZStoryLanguage lang) {
  std::string t = foldAsciiLower(trimLowerUtf8(cmd));
  if (t.empty()) return true;
  if (isDirectionWord(t, lang)) return true;
  return inDelimList(
      t,
      "look l i inv inventory wait z g again undo regarder r voir inventaire attendre "
      "encore annuler mirar m inventario esperar otra deshacer schau schaue sieh "
      "inventar warte warten nochmal zurueck guarda aspetta ancora annulla",
      ' ');
}

bool ZLexicon::isUndoCommand(const std::string& cmd) const {
  return inDelimList(foldAsciiLower(trimLowerUtf8(cmd)),
                     "undo annuler deshacer zurueck annulla", ' ');
}

bool ZLexicon::isQuestionPrompt(const std::string& prose) const {
  if (prose.empty()) return false;
  if (prose.back() == '?') return true;
  return anySubstrInPipeList(foldAsciiLower(prose), "yes or no|oui ou non|si o no|ja oder nein");
}

bool ZLexicon::isPrepositionForStory(const std::string& word) const {
  std::string f = foldAsciiLower(word);
  for (const auto& p : _prepositions) {
    if (foldAsciiLower(p) == f) return true;
  }
  return false;
}

bool ZLexicon::isKnownVerb(const std::string& cleanWord) const {
  if (cleanWord.empty()) return false;
  char folded[64];
  size_t flen = foldAsciiLowerInto(cleanWord.data(), cleanWord.size(), folded, sizeof(folded));
  return inWordIndex(_validVerbsIndex, folded, flen);
}

bool ZLexicon::isDictionaryWord(const ZMachine& vm, const std::string& cleanWord) const {
  if (cleanWord.empty()) return false;
  return vm.lookupDictionaryWord(cleanWord.c_str(), cleanWord.size()) != 0;
}

bool ZLexicon::isInteractiveProseWord(const ZMachine& vm, const std::string& rawToken,
                                      std::string& outClean) const {
  outClean = normalizeToken(rawToken);
  if (outClean.size() < 2) return false;
  char folded[64];
  size_t flen = foldAsciiLowerInto(outClean.data(), outClean.size(), folded, sizeof(folded));
  if (isNonInteractiveFolded(folded, flen)) return false;
  return isDictionaryWord(vm, outClean);
}

// ── Room Memory, Prose Observation & History ─────────────────────────────────

ZLexicon::RoomMemory* ZLexicon::findOrCreateRoom(const std::string& locKey) {
  if (locKey.empty()) return nullptr;
  for (auto& r : _rooms) {
    if (r.locationKey == locKey) return &r;
  }
  constexpr size_t kMaxRooms = 64;
  if (_rooms.size() >= kMaxRooms) {
    _rooms.erase(_rooms.begin());
  }
  RoomMemory rm{};
  rm.locationKey = locKey;
  _rooms.push_back(std::move(rm));
  return &_rooms.back();
}

const ZLexicon::RoomMemory* ZLexicon::findRoom(const std::string& locKey) const {
  if (locKey.empty()) return nullptr;
  for (const auto& r : _rooms) {
    if (r.locationKey == locKey) return &r;
  }
  return nullptr;
}

void ZLexicon::pushUniqueFront(std::vector<ContextWord>& list, const ContextWord& cw, size_t maxCap) {
  if (cw.fullWord.empty() || cw.dictAddr == 0) return;
  for (auto it = list.begin(); it != list.end(); ++it) {
    if (it->dictAddr == cw.dictAddr) {
      list.erase(it);
      break;
    }
  }
  list.insert(list.begin(), cw);
  while (list.size() > maxCap) list.pop_back();
}

void ZLexicon::removeByDictAddr(std::vector<ContextWord>& list, uint16_t addr) {
  if (addr == 0) return;
  for (auto it = list.begin(); it != list.end(); ++it) {
    if (it->dictAddr == addr) {
      list.erase(it);
      return;
    }
  }
}

void ZLexicon::rebuildRecentStrings() {
  _recentContextWords.clear();
  for (const auto& c : _contextEntries) {
    _recentContextWords.push_back(c.fullWord);
  }
}

void ZLexicon::observeLocation(const std::string& locationName) {
  std::string key = foldAsciiLower(trimLowerUtf8(locationName));
  if (key.empty()) return;
  _currentLocKey = key;
  (void)findOrCreateRoom(key);
}

void ZLexicon::observeProse(const ZMachine& vm, const std::string& text) {
  if (!vm.isLoaded() || text.empty()) return;

  std::string foldedText = foldAsciiLower(text);
  bool failed = anySubstrInPipeList(foldedText, packFor(_language).failPhrases);

  // 1. Outcome-based held-item & room-pinned-noun inference from player's last command.
  if (!_pendingVerb.empty() && !failed) {
    auto* rm = findOrCreateRoom(_currentLocKey);
    const ContextWord primaryHead =
        _pendingPrimaryWords.empty() ? ContextWord{} : _pendingPrimaryWords.back();
    const ContextWord secondaryHead =
        _pendingSecondaryWords.empty() ? ContextWord{} : _pendingSecondaryWords.back();
    const std::string pv = foldAsciiLower(_pendingVerb);

    if (inDelimList(pv, "take get grab prendre ramasser coger nimm nehmen prendi", ' ') &&
        primaryHead.dictAddr != 0) {
      pushUniqueFront(_heldItems, primaryHead, 24);
      pushUniqueFront(_contextEntries, primaryHead, 48);
      if (rm) removeByDictAddr(rm->pinnedWords, primaryHead.dictAddr);
    } else if (inDelimList(pv, "drop throw poser jeter dejar lanzar lege wirf posa lancia", ' ') &&
               primaryHead.dictAddr != 0) {
      removeByDictAddr(_heldItems, primaryHead.dictAddr);
      if (rm) {
        pushUniqueFront(rm->pinnedWords, primaryHead, 8);
        pushUniqueFront(rm->words, primaryHead, 24);
      }
    } else if (inDelimList(pv, "put mettre poner stecke metti", ' ') && primaryHead.dictAddr != 0) {
      removeByDictAddr(_heldItems, primaryHead.dictAddr);
      if (rm) {
        for (auto it = _pendingSecondaryWords.rbegin(); it != _pendingSecondaryWords.rend(); ++it) {
          pushUniqueFront(rm->pinnedWords, *it, 8);
          pushUniqueFront(rm->words, *it, 24);
        }
      }
    } else if (inDelimList(pv, "give donner dar gib dai", ' ') && primaryHead.dictAddr != 0) {
      removeByDictAddr(_heldItems, primaryHead.dictAddr);
    } else if (primaryHead.dictAddr != 0 &&
               inDelimList(pv,
                           "turn on|turn off|wave|wind|ring|light|wear|read|allumer|eteindre|"
                           "porter|lire|encender|apagar|leer|schalte|lies|accendi|spegni|leggi",
                           '|')) {
      pushUniqueFront(_heldItems, primaryHead, 24);
    } else if (rm && !_pendingPrimaryWords.empty() &&
               inDelimList(pv,
                           "open close move push pull press turn unlock lock rub raise lower "
                           "board enter tie ask tell talk go ouvrir fermer deplacer pousser tirer "
                           "tourner deverrouiller verrouiller frotter entrer attacher fouiller "
                           "parler demander dire aller abrir cerrar empujar girar buscar preguntar "
                           "hablar ir oeffne schliesse druecke ziehe drehe durchsuche frage sprich "
                           "gehe apri chiudi spingi gira cerca chiedi parla vai",
                           ' ')) {
      for (auto it = _pendingPrimaryWords.rbegin(); it != _pendingPrimaryWords.rend(); ++it) {
        pushUniqueFront(rm->pinnedWords, *it, 8);
      }
      if (_pendingPrimaryWords.size() >= 2) {
        const std::string& f = _pendingPrimaryWords[0].fullWord;
        const std::string& s = _pendingPrimaryWords[1].fullWord;
        bool bDup = false;
        for (const auto& b : _bigrams) {
          if (b.first == f && b.second == s) { bDup = true; break; }
        }
        if (!bDup) {
          _bigrams.insert(_bigrams.begin(), BigramEntry{f, s});
          while (_bigrams.size() > 64) _bigrams.pop_back();
        }
      }
    }

    if (secondaryHead.dictAddr != 0 &&
        inDelimList(pv,
                    "attack kill turn dig light unlock inflate cut attaquer frapper creuser "
                    "allumer deverrouiller couper atacar cortar greife schneide attacca taglia",
                    ' ')) {
      pushUniqueFront(_heldItems, secondaryHead, 24);
    }
  }

  // 2. Tokenize newly printed prose: extract interactive words and adjacent bigrams.
  std::vector<ContextWord> found;
  std::string prevWord;
  bool prevSentenceEnded = true;

  size_t i = 0;
  while (i < text.size()) {
    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
    size_t j = i;
    while (j < text.size() && !std::isspace(static_cast<unsigned char>(text[j]))) ++j;
    if (j > i) {
      char lastCh = text[j - 1];
      bool endsSentence = (lastCh == '.' || lastCh == '!' || lastCh == '?' ||
                           lastCh == ',' || lastCh == ';' || lastCh == ':');
      std::string raw(text.data() + i, j - i);
      std::string clean = normalizeToken(raw);
      char foldedBuf[64];
      size_t flen = clean.empty() ? 0 : foldAsciiLowerInto(clean.data(), clean.size(), foldedBuf, sizeof(foldedBuf));

      if (!isNonInteractiveFolded(foldedBuf, flen)) {
        uint16_t addr = vm.lookupDictionaryWord(clean.c_str(), clean.size());
        if (addr != 0) {
          bool dup = false;
          for (const auto& f : found) {
            if (f.dictAddr == addr) { dup = true; break; }
          }
          if (!dup) found.push_back(ContextWord{clean, addr});

          if (!prevSentenceEnded && !prevWord.empty() && prevWord != clean) {
            bool bDup = false;
            for (const auto& b : _bigrams) {
              if (b.first == prevWord && b.second == clean) { bDup = true; break; }
            }
            if (!bDup) {
              _bigrams.insert(_bigrams.begin(), BigramEntry{prevWord, clean});
              while (_bigrams.size() > 64) _bigrams.pop_back();
            }
          }
          prevWord = clean;
          prevSentenceEnded = endsSentence;
        } else {
          prevWord.clear();
          prevSentenceEnded = true;
        }
      } else {
        prevWord.clear();
        prevSentenceEnded = true;
      }
    }
    i = j;
  }

  for (auto it = found.rbegin(); it != found.rend(); ++it) {
    pushUniqueFront(_contextEntries, *it, 48);
  }

  if (_pendingWasInventory && !failed) {
    for (auto it = found.rbegin(); it != found.rend(); ++it) {
      pushUniqueFront(_heldItems, *it, 24);
    }
  } else if (!found.empty() && !_currentLocKey.empty()) {
    bool skipRoomUpdate = anySubstrInPipeList(
        foldedText, "you have died|you are carrying|vous etes mort|vous avez:|vous portez");
    if (!skipRoomUpdate) {
      if (auto* rm = findOrCreateRoom(_currentLocKey)) {
        for (auto it = found.rbegin(); it != found.rend(); ++it) {
          pushUniqueFront(rm->words, *it, 20);
        }
      }
    }
  }

  _pendingVerb.clear();
  _pendingPrimaryWords.clear();
  _pendingSecondaryWords.clear();
  _pendingWasInventory = false;
  rebuildRecentStrings();
}

void ZLexicon::recordCommand(const std::string& cmd) {
  std::string trimmed = trimLowerUtf8(cmd);
  if (trimmed.empty()) return;
  if (isStoryTrivialMove(trimmed)) return;

  for (auto it = _commandHistory.begin(); it != _commandHistory.end(); ++it) {
    if (*it == trimmed) {
      _commandHistory.erase(it);
      break;
    }
  }
  _commandHistory.insert(_commandHistory.begin(), trimmed);
  constexpr size_t kMaxHistory = 32;
  while (_commandHistory.size() > kMaxHistory) {
    _commandHistory.pop_back();
  }

  for (auto it = _historyEntries.begin(); it != _historyEntries.end(); ++it) {
    if (it->cmd == trimmed && it->locationKey == _currentLocKey) {
      _historyEntries.erase(it);
      break;
    }
  }
  _historyEntries.insert(_historyEntries.begin(), HistoryEntry{trimmed, _currentLocKey});
  while (_historyEntries.size() > 48) {
    _historyEntries.pop_back();
  }
}

void ZLexicon::recordCommand(const ZMachine& vm, const std::string& cmd) {
  recordCommand(cmd);

  _pendingVerb.clear();
  _pendingPrimaryWords.clear();
  _pendingSecondaryWords.clear();
  _pendingWasInventory = false;

  std::string t = trimLowerUtf8(cmd);
  if (t.empty()) return;
  if (inDelimList(foldAsciiLower(t), "i inv inventory inventaire inventario inventar", ' ')) {
    _pendingWasInventory = true;
    return;
  }

  std::vector<std::string> toks;
  size_t i = 0;
  while (i < t.size()) {
    while (i < t.size() && t[i] == ' ') ++i;
    size_t j = i;
    while (j < t.size() && t[j] != ' ') ++j;
    if (j > i) toks.push_back(t.substr(i, j - i));
    i = j;
  }
  if (toks.empty()) return;

  size_t objStart = 1;
  if (toks.size() >= 2 && (toks[0] == "turn" || toks[0] == "switch") &&
      (toks[1] == "on" || toks[1] == "off")) {
    _pendingVerb = toks[0] + " " + toks[1];
    objStart = 2;
  } else {
    _pendingVerb = toks[0];
  }

  bool seenPrep = false;
  for (size_t k = objStart; k < toks.size(); ++k) {
    const std::string& tok = toks[k];
    if (isPrepositionForStory(tok)) {
      seenPrep = true;
      continue;
    }
    if (isStoryStopWord(tok) || isStoryDirectionWord(tok)) continue;
    uint16_t addr = vm.lookupDictionaryWord(tok.c_str(), tok.size());
    if (addr == 0) continue;
    ContextWord cw{tok, addr};
    pushUniqueFront(_contextEntries, cw, 48);
    if (!seenPrep) {
      _pendingPrimaryWords.push_back(cw);
    } else {
      _pendingSecondaryWords.push_back(cw);
    }
  }
  rebuildRecentStrings();
}

bool ZLexicon::isHeldFirstPrompt(const std::string& cmdBuf) const {
  std::string t = foldAsciiLower(trimLowerUtf8(cmdBuf));
  if (t.empty()) return false;

  if (inDelimList(
          t,
          "drop|put|give|throw|wear|eat|drink|wave|wind|ring|light|turn on|turn off|read|pour|"
          "tie|untie|burn|poser|mettre|donner|jeter|porter|enlever|manger|boire|allumer|eteindre|"
          "lire|verser|bruler|attacher|detacher|dejar|poner|dar|lanzar|vestir|quitar|comer|beber|"
          "encender|apagar|leer|quemar|atar|lege|stecke|gib|wirf|trage|iss|trinke|lies|schalte|"
          "binde|posa|metti|dai|lancia|indossa|togli|mangia|bevi|accendi|spegni|leggi|brucia|lega",
          '|')) {
    return true;
  }

  size_t sp = t.find_last_of(' ');
  std::string last = (sp == std::string::npos) ? t : t.substr(sp + 1);
  return inDelimList(last, "with avec con mit", ' ');
}

std::vector<std::string> ZLexicon::suggestNounsForCommand(const ZMachine& vm,
                                                          const std::string& cmdBuf,
                                                          size_t maxResults) const {
  std::vector<std::string> out;
  if (maxResults == 0) return out;

  std::vector<uint16_t> seenAddrs;
  std::string t = trimLowerUtf8(cmdBuf);
  size_t i = 0;
  while (i < t.size()) {
    while (i < t.size() && t[i] == ' ') ++i;
    size_t j = i;
    while (j < t.size() && t[j] != ' ') ++j;
    if (j > i) {
      std::string tok = t.substr(i, j - i);
      if (!isStoryStopWord(tok) && !isPrepositionForStory(tok) && !isKnownVerb(tok)) {
        uint16_t a = vm.lookupDictionaryWord(tok.c_str(), tok.size());
        if (a != 0) seenAddrs.push_back(a);
      }
    }
    i = j;
  }

  auto addFrom = [&](const std::vector<ContextWord>& src) {
    for (const auto& cw : src) {
      if (out.size() >= maxResults) return;
      bool dup = false;
      for (uint16_t a : seenAddrs) {
        if (a == cw.dictAddr) { dup = true; break; }
      }
      if (dup) continue;
      seenAddrs.push_back(cw.dictAddr);
      out.push_back(cw.fullWord);
    }
  };

  const RoomMemory* rm = findRoom(_currentLocKey);
  if (isHeldFirstPrompt(cmdBuf)) {
    addFrom(_heldItems);
    if (rm) {
      addFrom(rm->pinnedWords);
      addFrom(rm->words);
    }
    addFrom(_contextEntries);
  } else {
    if (rm) {
      addFrom(rm->pinnedWords);
      addFrom(rm->words);
    }
    addFrom(_contextEntries);
    addFrom(_heldItems);
  }
  return out;
}

std::vector<std::string> ZLexicon::suggestPrepositionsForCommand(const std::string& cmdBuf,
                                                                 size_t maxResults) const {
  std::vector<std::string> out;
  if (maxResults == 0) return out;

  std::string folded = foldAsciiLower(trimLowerUtf8(cmdBuf));
  size_t sp = folded.find(' ');
  std::string verb = (sp == std::string::npos) ? folded : folded.substr(0, sp);

  const char* preferred = nullptr;
  if (inDelimList(verb,
                  "ask tell talk say answer parler demander dire repondre preguntar hablar decir "
                  "frage sprich sage chiedi parla di",
                  ' ')) {
    preferred = "about|de|a|to|sobre|zu|di";
  } else if (inDelimList(verb, "give go show donner aller dar ir gib gehe dai vai", ' ')) {
    preferred = "to|a|au|vers|dans|in|zu";
  } else if (inDelimList(verb,
                         "attack kill cut dig unlock lock break inflate attaquer couper creuser "
                         "deverrouiller verrouiller casser frapper atacar cortar cavar greife "
                         "schneide grabe attacca taglia scava",
                         ' ')) {
    preferred = "with|avec|con|mit";
  }

  auto pushPrep = [&](const std::string& pr) {
    if (out.size() >= maxResults) return;
    if (inDelimList(foldAsciiLower(pr), "all tout todo alles tutto", ' ')) return;
    for (const auto& existing : out) {
      if (existing == pr) return;
    }
    out.push_back(pr);
  };

  if (preferred) {
    const char* p = preferred;
    while (*p && out.size() < maxResults) {
      while (*p == '|') ++p;
      if (!*p) break;
      const char* s = p;
      while (*p && *p != '|') ++p;
      std::string want(s, static_cast<size_t>(p - s));
      for (const auto& pr : _prepositions) {
        if (foldAsciiLower(pr) == want) {
          pushPrep(pr);
          break;
        }
      }
    }
  }

  for (const auto& pr : _prepositions) {
    pushPrep(pr);
    if (out.size() >= maxResults) break;
  }
  return out;
}

std::string ZLexicon::bigramFollower(const std::string& word) const {
  std::string wf = foldAsciiLower(trimLowerUtf8(word));
  if (wf.empty()) return {};
  for (const auto& b : _bigrams) {
    if (foldAsciiLower(b.first) == wf) return b.second;
  }
  return {};
}

std::vector<std::string> ZLexicon::rankedHistoryForRoom(size_t maxResults) const {
  std::vector<std::string> out;
  auto addUnique = [&](const std::string& c) {
    if (out.size() >= maxResults) return;
    for (const auto& e : out) {
      if (e == c) return;
    }
    out.push_back(c);
  };

  if (!_currentLocKey.empty()) {
    size_t roomAdded = 0;
    for (const auto& he : _historyEntries) {
      if (he.locationKey == _currentLocKey) {
        size_t before = out.size();
        addUnique(he.cmd);
        if (out.size() > before && ++roomAdded >= 3) break;
      }
    }
  }
  for (const auto& c : _commandHistory) {
    addUnique(c);
    if (out.size() >= maxResults) break;
  }
  return out;
}

std::vector<std::string> ZLexicon::rankedWordsForPalette(const ZMachine& vm,
                                                         const std::string& cmdBuf) const {
  return suggestNounsForCommand(vm, cmdBuf, 44);
}

std::vector<std::string> ZLexicon::autocomplete(const ZMachine& vm, const std::string& prefix,
                                                size_t maxResults) const {
  std::vector<std::string> out;
  std::vector<uint16_t> seenDictAddrs;
  if (prefix.empty() || maxResults == 0) return out;

  std::string pFolded = foldAsciiLower(prefix);
  if (pFolded.empty()) return out;

  auto addUnique = [&](const std::string& cand) {
    if (out.size() >= maxResults) return;
    if (foldAsciiLower(cand) == pFolded) return;
    for (const auto& e : out) {
      if (e == cand) return;
    }
    uint16_t addr = 0;
    if (cand.find(' ') == std::string::npos) {
      addr = vm.lookupDictionaryWord(cand.c_str(), cand.size());
      if (addr != 0) {
        for (uint16_t a : seenDictAddrs) {
          if (a == addr) return;
        }
        seenDictAddrs.push_back(addr);
      }
    }
    out.push_back(cand);
  };

  for (const auto& cw : _heldItems) {
    if (startsWithFolded(cw.fullWord, pFolded)) addUnique(cw.fullWord);
    if (out.size() >= maxResults) return out;
  }
  if (const RoomMemory* rm = findRoom(_currentLocKey)) {
    for (const auto& cw : rm->words) {
      if (startsWithFolded(cw.fullWord, pFolded)) addUnique(cw.fullWord);
      if (out.size() >= maxResults) return out;
    }
  }
  for (const auto& w : _recentContextWords) {
    if (startsWithFolded(w, pFolded)) addUnique(w);
    if (out.size() >= maxResults) return out;
  }
  for (const auto& v : _allValidVerbs) {
    if (startsWithFolded(v, pFolded)) addUnique(v);
    if (out.size() >= maxResults) return out;
  }
  if (!_dictLoaded) {
    vm.extractDictionaryWords(_dictWords);
    std::sort(_dictWords.begin(), _dictWords.end());
    _dictWords.erase(std::unique(_dictWords.begin(), _dictWords.end()), _dictWords.end());
    _dictLoaded = true;
  }
  for (const auto& d : _dictWords) {
    if (startsWithFolded(d, pFolded)) addUnique(d);
    if (out.size() >= maxResults) return out;
  }

  return out;
}

}  // namespace eenk
