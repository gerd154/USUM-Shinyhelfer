#include "counter.h"
#include "edition.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define COUNTER_MAGIC 0x31544b41u
#define MOON_DIRECTORY "/luma/plugins/00040000001B5100/"
#define SUN_DIRECTORY "/luma/plugins/00040000001B5000/"
_Static_assert(sizeof MOON_DIRECTORY == sizeof SUN_DIRECTORY, "Directory widths must match");
#define EDITION_PATH(suffix) (*(ultra_sun ? &(SUN_DIRECTORY suffix) : &(MOON_DIRECTORY suffix)))
#define LEGACY_DIRECTORY EDITION_PATH("")
#define DATA_DIRECTORY EDITION_PATH("Shinyhelfer")
#define COUNTER_DIRECTORY MOON_DIRECTORY "Shinyhelfer/Jagden/" /* Buffer sizes and offsets only. */
#define DATA_PATH(name) EDITION_PATH("Shinyhelfer/" name)
#define ARCHIVE_PATH DATA_PATH("Archiv/archiv.dat")
#define ARCHIVE_BACKUP DATA_PATH("Sicherungen/archiv.bak")
#define ARCHIVE_TEMP DATA_PATH("Archiv/archiv.tmp")
#define ARKTOS_PATH DATA_PATH("Jagden/arktos.dat")
#define TARGET_PATH DATA_PATH("Jagden/ziel.dat")
#define COUNTING_PATH DATA_PATH("Einstellungen/zaehlung.dat")
#define RECENT_PATH DATA_PATH("Jagden/kurzliste.dat")
// Archive records keep their original width. Older entries have no high bits set.
#define ARCHIVE_BALL_SHIFT 18u
#define HUNT_KEY_MASK ((1u << ARCHIVE_BALL_SHIFT) - 1u)

const struct HuntTarget hunt_targets[] = {
    {793, "ANEGO"}, {641, "BOREOS"}, {250, "HO-OH"}, {243, "RAIKOU"}, {144, "ARKTOS"}, {638, "COBALIUM"},
    {488, "CRESSELIA"}, {645, "DEMETEROS"}, {381, "LATIOS"}, {383, "GROUDON"},
    {483, "DIALGA"}, {485, "HEATRAN"}, {643, "RESHIRAM"}, {716, "XERNEAS"}, {244, "ENTEI"}, {487, "GIRATINA"},
    {797, "KAGURON"}, {798, "KATAGAMI"}, {382, "KYOGRE"}, {646, "KYUREM"}, {146, "LAVADOS"},
    {380, "LATIAS"}, {249, "LUGIA"},
    {794, "MASSKITO"}, {150, "MEWTU"}, {484, "PALKIA"}, {384, "RAYQUAZA"},
    {378, "REGICE"}, {486, "REGIGIGAS"}, {377, "REGIROCK"},
    {379, "REGISTEEL"}, {795, "SCHABELLE"}, {799, "SCHLINGKING"}, {480, "SELFE"}, {245, "SUICUNE"},
    {639, "TERRAKIUM"}, {482, "TOBUTZ"}, {481, "VESPRIT"},
    {640, "VIRIDIUM"}, {796, "VOLTRIANT"}, {642, "VOLTOLOS"}, {717, "YVELTAL"},
    {145, "ZAPDOS"}, {644, "ZEKROM"},
};
const unsigned hunt_target_count = sizeof hunt_targets / sizeof hunt_targets[0];


static const char *const species_names[] = {
#include "species.inc"
};

static const u16 alola_species[] = {
    19, 20, 26, 27, 28, 37, 38, 50, 51, 52, 53, 74, 75, 76, 88, 89, 103, 105
};

// Keep legacy legend/UB keys. Static entries use the upper half of the
// form field in the new wild method, within the archive's existing 18 bits.
#define STATIC_FORM_BASE 32u
static const struct StaticHunt {
    u16 species;
    const char *location;
    bool shiny_locked;
} static_hunts[] = {
    {132, "ROUTE 9: POLIZEIREVIER", false},
    {132, "KONIKONI: DITTO 2", false},
    {132, "KONIKONI: DITTO 3", false},
    {132, "KONIKONI: DITTO 4", false},
    {132, "KONIKONI: DITTO 5", false},
    {23, "ROUTE 2: ERSTER HINTERHALT", false},
    {767, "ROUTE 8", false},
    {767, "DIVIDING PEAK TUNNEL", false},
    {767, "FELSKUESTE VON PONI", false},
    {739, "ROUTE 10: BEERENHAUFEN", false},
    {739, "ULA-ULA-STRAND: BEERENHAUFEN", false},
    {739, "ROUTE 16: BEERENHAUFEN", false},
    {739, "ROUTE 17: BEERENHAUFEN", false},
    {805, "WALD VON PONI", false},
    {800, "MOUNT LANAKILA: KRATER", true},
    {718, "FINALHOEHLE", true},
    {785, "RUINEN DES KRIEGES", true},
    {786, "RUINEN DES LEBENS", true},
    {787, "RUINEN DES GEDEIHENS", true},
    {788, "RUINEN DER HEIMKEHR", true},
    {792, "MAHALO-BERGPFAD", true},
    {97, "HAUHOLI: HYPNO 1", true},
    {97, "HAUHOLI: HYPNO 2", true},
    {97, "HAUHOLI: HYPNO 3", true},
    {760, "HAUHOLI: VORFUEHRUNG", true},
    {92, "TRAINERSCHULE", true},
    {425, "TRAINERSCHULE", true},
    {592, "ROUTE 14: WEIBLICHES QUABBEL", true},
    {127, "KOKOWEI-INSEL", true},
    {101, "TEAM-ROCKET-SCHLOSS", true},
    {769, "ROUTE 15: SANDBURG", true},
};
static const struct StaticHunt *edition_static_target(unsigned index)
{
    static const struct StaticHunt kopplosio = {806, "WALD VON PONI", false};
    static const struct StaticHunt solgaleo = {791, "MAHALO-BERGPFAD", true};
    const struct StaticHunt *target = &static_hunts[index];
    if (ultra_sun && target->species == 805) return &kopplosio;
    if (ultra_sun && target->species == 792) return &solgaleo;
    return target;
}
#define STATIC_COUNT (sizeof static_hunts / sizeof static_hunts[0])
_Static_assert(STATIC_COUNT <= 64u - STATIC_FORM_BASE, "Static keys must fit the archive");

u32 hunt_key(enum HuntMethod method, u32 species, u32 form)
{
    return ((u32)method << 16) | ((form & 63u) << 10) | (species & 1023u);
}

static u32 hunt_species(u32 key) { return key & 1023u; }
static u32 hunt_form(u32 key) { return (key >> 10) & 63u; }

enum HuntMethod hunt_method(u32 key)
{
    const enum HuntMethod method = (key & HUNT_KEY_MASK) >> 16;
    return method == HUNT_WILD && hunt_form(key) >= STATIC_FORM_BASE ? HUNT_STATIC : method;
}

static const struct GiftTarget {
    u16 species;
    enum GiftVariant variant;
    const char *name;
} gift_targets[] = {
    {772, GIFT_STANDARD, NULL},
    {803, GIFT_STANDARD, NULL},
    {722, GIFT_STANDARD, NULL},
    {725, GIFT_STANDARD, NULL},
    {728, GIFT_STANDARD, NULL},
    {133, GIFT_EGG, "EVOLI-GESCHENK-EI"},
    {137, GIFT_STANDARD, NULL},
    {142, GIFT_STANDARD, NULL},
    {25, GIFT_SURF, "PIKACHU MIT SURFER"},
    {25, GIFT_PARTNER_CAP, "CAP-PIKACHU"},
};
#define GIFT_COUNT (sizeof gift_targets / sizeof gift_targets[0])

static const struct GiftTarget *gift_hunt(u32 key)
{
    if (hunt_method(key) != HUNT_GIFT) return NULL;
    for (unsigned i = 0; i < GIFT_COUNT; ++i)
        if (gift_targets[i].species == hunt_species(key) && gift_targets[i].variant == hunt_form(key))
            return &gift_targets[i];
    return NULL;
}

const char *gift_hunt_name(u32 target)
{
    const struct GiftTarget *gift = gift_hunt(target);
    return gift ? (gift->name ? gift->name : species_names[gift->species]) : NULL;
}

bool gift_hunt_key(u32 target) { return gift_hunt(target) != NULL; }

bool gift_is_starter(u32 target)
{
    if (hunt_method(target) != HUNT_GIFT) return false;
    const unsigned species = hunt_species(target);
    return species == 722 || species == 725 || species == 728;
}

enum HuntGender hunt_gender(u32 key)
{
    return (key >> ARCHIVE_BALL_SHIFT) & 3u;
}

u32 hunt_with_gender(u32 key, enum HuntGender gender)
{
    return (key & HUNT_KEY_MASK) | ((u32)gender << ARCHIVE_BALL_SHIFT);
}

bool hunt_gender_choice(u32 key)
{
    if (hunt_method(key) == HUNT_GIFT && hunt_form(key) == GIFT_PARTNER_CAP) return false;
    // This fixed encounter only produces female Frillish.
    if (hunt_method(key) == HUNT_STATIC && hunt_species(key) == 592) return false;
    static const u16 dimorphic[] = {
        3,12,19,20,25,26,41,42,44,45,64,65,84,85,97,111,112,118,119,123,
        129,130,154,165,166,178,185,186,190,194,195,198,202,203,207,
        208,212,214,215,217,221,224,229,232,255,256,257,267,269,272,274,
        275,307,308,315,316,317,322,323,332,350,369,396,397,398,399,400,
        401,402,403,404,405,407,415,417,418,419,424,443,444,445,449,450,
        453,454,456,457,459,460,461,464,465,473,521,592,593,668,678,
    };
    for (unsigned i = 0; i < sizeof dimorphic / sizeof dimorphic[0]; ++i)
        if (dimorphic[i] == hunt_species(key)) return true;
    return false;
}

const char *hunt_gender_name(enum HuntGender gender)
{
    static const char *const names[] = {"UNBEKANNT", "MAENNLICH", "WEIBLICH", "GESCHLECHTSLOS"};
    return names[gender & 3u];
}

bool hunt_matches(u32 key, u32 species, u32 form, enum HuntGender gender)
{
    if (!key || hunt_species(key) != species) return false;
    const enum HuntMethod method = hunt_method(key);
    if ((method == HUNT_WILD || method == HUNT_SOS || method == HUNT_GIFT) && hunt_form(key) != form) return false;
    if (method == HUNT_STATIC && species == 592 && gender != GENDER_FEMALE) return false;
    return !hunt_gender(key) || hunt_gender(key) == gender;
}

static const struct StaticHunt *static_hunt(u32 key)
{
    const unsigned index = hunt_form(key) - STATIC_FORM_BASE;
    if (hunt_method(key) != HUNT_STATIC || index >= STATIC_COUNT) return NULL;
    const struct StaticHunt *entry = edition_static_target(index);
    if (entry->species == hunt_species(key)) return entry;
    if (static_hunts[index].species == hunt_species(key)) return &static_hunts[index];
    static const struct StaticHunt sun_only[] = {{806, "WALD VON PONI", false}, {791, "MAHALO-BERGPFAD", true}};
    if (static_hunts[index].species == 805 && hunt_species(key) == 806) return &sun_only[0];
    if (static_hunts[index].species == 792 && hunt_species(key) == 791) return &sun_only[1];
    return NULL;
}

const char *static_hunt_location(u32 key)
{
    const struct StaticHunt *target = static_hunt(key);
    return target ? target->location : "";
}

bool static_hunt_shiny_locked(u32 key)
{
    const struct StaticHunt *target = static_hunt(key);
    return target && target->shiny_locked;
}

static bool ultra_beast(u32 species)
{
    return species >= 793 && species <= 799;
}

static bool warp_target(u32 species)
{
    for (unsigned i = 0; i < hunt_target_count; ++i)
        if (hunt_targets[i].species == species) return true;
    return false;
}

static bool edition_warp_target(u32 species)
{
    switch (species) {
    case 243: case 250: case 381: case 383: case 483: case 485:
    case 641: case 643: case 716: case 794: case 798:
        return ultra_sun;
    case 244: case 249: case 380: case 382: case 484: case 486:
    case 642: case 644: case 717: case 795: case 797:
        return !ultra_sun;
    default: return warp_target(species);
    }
}

bool hunt_warp_available(u32 key)
{
    return key && edition_warp_target(hunt_species(key));
}

static bool wild_target(u32 species)
{
    return species && species <= HUNT_SPECIES_MAX && !warp_target(species) &&
        species != 718 && !(species >= 785 && species <= 792) &&
        !(species >= 800 && species <= 807) && species != 772 && species != 773;
}

static bool alola_form(u32 species)
{
    for (unsigned i = 0; i < HUNT_SOS_VARIANTS; ++i)
        if (alola_species[i] == species) return true;
    return false;
}

const char *hunt_target_category(u32 key)
{
    const enum HuntMethod method = hunt_method(key);
    if (gift_is_starter(key)) return "STARTER";
    if (method != HUNT_LEGEND) return hunt_method_name(method);
    const u32 species = hunt_species(key);
    // Generation 7 Ultra Beast species IDs: 793-799 and 803-806.
    if ((species >= 793 && species <= 799) || (species >= 803 && species <= 806))
        return "ULTRABESTIE";
    return "LEGENDE";
}

const char *hunt_method_name(enum HuntMethod method)
{
    if (method == HUNT_SOS) return "SOS";
    if (method == HUNT_GIFT) return "GESCHENKE";
    if (method == HUNT_WILD) return "WILD";
    if (method == HUNT_STATIC) return "STATIC";
    if (method == HUNT_BEAST) return "ULTRABESTIEN";
    return "LEGENDEN";
}

static const char *display_form(u32 species, u32 form)
{
    static const char *const lycanroc[] = {"TAGFORM", "NACHTFORM", "ZWIELICHTFORM"};
    static const char *const oricorio[] = {"ROT", "GELB", "ROSA", "VIOLETT"};
    static const char *const pumpkin[] = {"M", "S", "L", "XL"};
    static const char *const flower[] = {"ROT", "GELB", "ORANGE", "BLAU", "WEISS"};
    if (species == 744 && form == 1) return "TEMPOMACHER";
    if ((species == 422 || species == 423) && form < 2) return form ? "OSTFORM" : "WESTFORM";
    if (species == 718 && form < 2) return form ? "10%" : "50%";
    if (species == 745 && form < 3) return lycanroc[form];
    if (species == 741 && form < 4) return oricorio[form];
    if ((species == 710 || species == 711) && form < 4) return pumpkin[form];
    if (species >= 669 && species <= 671 && form < 5) return flower[form];
    if (species == 670 && form == 5) return "EWIGE BLUETE";
    return NULL;
}

const char *hunt_name(u32 key, char *buffer)
{
    const u32 species = hunt_species(key);
    const u32 form = hunt_form(key);
    if (!species || species > HUNT_SPECIES_MAX) return "UNBEKANNT";
    if (species == 25 && form == 7) return "CAP-PIKACHU";
    const char *gift = gift_hunt_name(key);
    if (gift) return gift;
    const char *name = species_names[species];
    if (hunt_method(key) == HUNT_STATIC) return name;
    const char *form_name = display_form(species, form);
    if (!form && !form_name) return name;
    unsigned n = 0;
    if (form == 1 && alola_form(species)) {
        const char *prefix = "ALOLA-";
        while (*prefix) buffer[n++] = *prefix++;
        while (*name) buffer[n++] = *name++;
    } else {
        while (*name) buffer[n++] = *name++;
        if (form_name) {
            buffer[n++] = ' ';
            while (*form_name && n < 31) buffer[n++] = *form_name++;
        } else {
            const char *suffix = " FORM ";
            while (*suffix) buffer[n++] = *suffix++;
            if (form >= 10) buffer[n++] = '0' + form / 10;
            buffer[n++] = '0' + form % 10;
        }
    }
    buffer[n] = 0;
    return buffer;
}

static const u16 wild_hunt_targets[] = {
#include "wild_targets.inc"
};
static const u16 sun_wild_hunt_targets[] = {
#include "wild_targets_sun.inc"
};

unsigned hunt_list_count(enum HuntMethod method)
{
    if (method == HUNT_SOS) return HUNT_SPECIES_MAX + HUNT_SOS_VARIANTS;
    if (method == HUNT_WILD) return ultra_sun ? sizeof sun_wild_hunt_targets / sizeof sun_wild_hunt_targets[0]
                         : sizeof wild_hunt_targets / sizeof wild_hunt_targets[0];
    if (method == HUNT_GIFT) return GIFT_COUNT;
    if (method == HUNT_STATIC) return STATIC_COUNT;
    if (method == HUNT_LEGEND || method == HUNT_BEAST) return hunt_target_count;
    return 0;
}

u32 hunt_warp_list_key(enum HuntMethod method, unsigned index)
{
    if ((method != HUNT_LEGEND && method != HUNT_BEAST) || index >= hunt_target_count) return 0;
    const u32 species = hunt_targets[index].species;
    return ultra_beast(species) == (method == HUNT_BEAST) ? species : 0;
}

u32 hunt_list_key(enum HuntMethod method, unsigned index)
{
    if (index >= hunt_list_count(method)) return 0;
    if (method == HUNT_GIFT) return hunt_key(method, gift_targets[index].species, gift_targets[index].variant);
    if (method == HUNT_STATIC)
        return hunt_key(HUNT_WILD, edition_static_target(index)->species, STATIC_FORM_BASE + index);
    if (method == HUNT_WILD) {
        const u16 entry = ultra_sun ? sun_wild_hunt_targets[index] : wild_hunt_targets[index];
        const u32 species = entry & 1023u;
        return wild_target(species) ? hunt_key(method, species, entry >> 10) : 0;
    }
    if (method == HUNT_SOS) {
        const u32 species = index < HUNT_SPECIES_MAX ? index + 1 : alola_species[index - HUNT_SPECIES_MAX];
        return hunt_key(method, species, index >= HUNT_SPECIES_MAX);
    }
    const u32 key = hunt_warp_list_key(method, index);
    return hunt_warp_available(key) ? key : 0;
}

static bool valid_target(u32 key)
{
    const u32 species = hunt_species(key);
    if (key >> 20 || hunt_gender(key) == GENDERLESS ||
        (hunt_gender(key) && !hunt_gender_choice(key))) return false;
    switch (hunt_method(key)) {
    case HUNT_LEGEND: return hunt_form(key) == 0 && warp_target(species);
    case HUNT_SOS: return species > 0 && species <= HUNT_SPECIES_MAX;
    case HUNT_GIFT: return gift_hunt_key(key);
    case HUNT_WILD: return wild_target(species) && hunt_form(key) < STATIC_FORM_BASE;
    case HUNT_STATIC: return static_hunt(key) != NULL;
    default: return false;
    }
}

static FS_Archive archive;
struct CounterRecord {
    u32 magic;
    u32 sequence;
    u32 value;
    u32 check;
};

static FS_Archive archive;
static LightLock counter_lock;
static u32 generation;
static u32 selection_generation;
static atomic_uint active_key;
static atomic_uint auto_method;
static u32 auto_generation;
#define AUTO_PATH DATA_PATH("Einstellungen/auto-ziel.dat")
static atomic_bool auto_target_error;

static bool select_locked(u32 key, bool automatic);
static u32 displaced_recent_hunt(u32 target);
static bool legacy_completed_hunt(u32 key, u32 encounters);
static atomic_bool counting_paused;
static atomic_uint balls;
static atomic_bool battle_active;
static atomic_uint sos_chain;
static atomic_uint ball_catch_target;
static atomic_uint ball_catch_count;
static atomic_uint ball_catch_gender;
static atomic_bool catch_save_error;
static atomic_bool ball_current_caught;
static atomic_bool ball_current_target_caught;
static u32 counting_generation;
static u32 recent_keys[RECENT_HUNT_LIMIT];
static bool save_record(FS_Path path, u32 *sequence, u32 value);
static bool save_record_with_magic(FS_Path path, u32 *sequence, u32 value, u32 magic);
static atomic_uint multihunt_config;
static u32 multihunt_generation;
struct MultiProgress {
    u32 config, anchor, base;
    bool started, boundary;
};
static struct MultiProgress active_multi;
#define MULTIHUNT_PATH DATA_PATH("Einstellungen/multihunt.dat")
#define MULTI_RECORD_MAGIC 0x4d554c40u

static bool initialized;
static bool storage_ready;
static atomic_uint counter_value;
static atomic_int save_status;

static u32 checksum(const struct CounterRecord *record)
{
    return (record->magic ^ record->sequence) * 16777619u ^ record->value;
}

static FS_Path path_for(const char *text, u32 length)
{
    return (FS_Path){ PATH_ASCII, length, text };
}

static FS_Path species_path(u32 species, char *buffer)
{
    if (species == 144) return path_for(ARKTOS_PATH, sizeof ARKTOS_PATH);
    memcpy(buffer, DATA_PATH("Jagden/pk000.dat"), sizeof DATA_PATH("Jagden/pk000.dat"));
    for (unsigned i = 0; i < 3; ++i) {
        buffer[sizeof COUNTER_DIRECTORY + 3 - i] = '0' + species % 10;
        species /= 10;
    }
    return path_for(buffer, sizeof DATA_PATH("Jagden/pk000.dat"));
}

static FS_Path base_hunt_path(u32 key, char *buffer)
{
    if (hunt_method(key) == HUNT_LEGEND) return species_path(hunt_species(key), buffer);
    memcpy(buffer, DATA_PATH("Jagden/sos000-00.dat"), sizeof DATA_PATH("Jagden/sos000-00.dat"));
    char *file = buffer + sizeof COUNTER_DIRECTORY - 1;
    const u32 species = hunt_species(key);
    const u32 form = hunt_form(key);
    if (hunt_method(key) == HUNT_GIFT) { file[0] = 'g'; file[1] = 'f'; file[2] = 't'; }
    if (hunt_method(key) == HUNT_WILD) { file[0] = 'w'; file[1] = 'l'; file[2] = 'd'; }
    if (hunt_method(key) == HUNT_STATIC) { file[0] = 's'; file[1] = 't'; file[2] = 'a'; }
    file[3] = '0' + species / 100;
    file[4] = '0' + species / 10 % 10;
    file[5] = '0' + species % 10;
    file[7] = '0' + (form >= 10 ? form / 10 : form);
    if (form >= 10) {
        file[8] = '0' + form % 10;
        return path_for(buffer, sizeof DATA_PATH("Jagden/sos000-00.dat"));
    }
    for (unsigned i = 8; i < 13; ++i) file[i] = file[i + 1];
    return path_for(buffer, sizeof DATA_PATH("Jagden/sos000-00.dat") - 1);
}

static FS_Path hunt_path(u32 key, char *buffer)
{
    const FS_Path path = base_hunt_path(key, buffer);
    const enum HuntGender gender = hunt_gender(key);
    if (!gender) return path;
    const char *original = path.data;
    const u32 dot = path.size - 5;
    for (u32 i = 0; i < dot; ++i) buffer[i] = original[i];
    buffer[dot] = '-';
    buffer[dot + 1] = gender == GENDER_MALE ? 'm' : 'w';
    for (u32 i = dot; i < path.size; ++i) buffer[i + 2] = ".dat"[i - dot];
    return path_for(buffer, path.size + 2);
}

static bool file_exists(FS_Path path, bool *exists)
{
    Handle file;
    const Result result = FSUSER_OpenFile(&file, archive, path, FS_OPEN_READ, 0);
    *exists = R_SUCCEEDED(result);
    if (*exists) return R_SUCCEEDED(FSFILE_Close(file));
    return R_SUMMARY(result) == RS_NOTFOUND;
}

static bool recover_archive(void)
{
    const FS_Path current = path_for(ARCHIVE_PATH, sizeof ARCHIVE_PATH);
    const FS_Path backup = path_for(ARCHIVE_BACKUP, sizeof ARCHIVE_BACKUP);
    bool has_current;
    bool has_backup;
    if (!file_exists(current, &has_current) || !file_exists(backup, &has_backup))
        return false;
    if (!has_current && has_backup)
        return R_SUCCEEDED(FSUSER_RenameFile(archive, backup, archive, current));
    return true;
}

static bool entry_name_equals(const FS_DirectoryEntry *entry, const char *name)
{
    unsigned i = 0;
    for (; name[i]; ++i) {
        u16 c = entry->name[i];
        if (c >= 'A' && c <= 'Z') c += 32;
        char expected = name[i];
        if (expected >= 'A' && expected <= 'Z') expected += 32;
        if (c != (u16)expected) return false;
    }
    return !entry->name[i];
}

static bool hunt_filename(const char *name)
{
    u32 species = 144, form = 0;
    enum HuntMethod method = HUNT_LEGEND;
    if (!strncmp(name, "arktos", 6)) name += 6;
    else {
        if (!strncmp(name, "pk", 2)) name += 2;
        else {
            if (!strncmp(name, "sos", 3)) method = HUNT_SOS;
            else if (!strncmp(name, "gft", 3)) method = HUNT_GIFT;
            else if (!strncmp(name, "sta", 3)) method = HUNT_STATIC;
            else if (!strncmp(name, "wld", 3)) method = HUNT_WILD;
            else return false;
            name += 3;
        }
        species = 0;
        for (unsigned i = 0; i < 3; ++i) {
            if (*name < '0' || *name > '9') return false;
            species = species * 10 + (*name++ - '0');
        }
        if (!species || species > HUNT_SPECIES_MAX) return false;
        if (method != HUNT_LEGEND) {
            if (name[0] != '-' || name[1] < '0' || name[1] > '9') return false;
            form = name[1] - '0';
            name += 2;
            if (*name >= '0' && *name <= '9') form = form * 10 + (*name++ - '0');
            if (form >= 64 || (method == HUNT_STATIC) != (form >= STATIC_FORM_BASE)) return false;
        }
    }
    u32 key = hunt_key(method == HUNT_STATIC ? HUNT_WILD : method, species, form);
    if (name[0] == '-' && (name[1] == 'm' || name[1] == 'w')) {
        key = hunt_with_gender(key, name[1] == 'm' ? GENDER_MALE : GENDER_FEMALE);
        name += 2;
    }
    return valid_target(key) && (!strcmp(name, ".dat") || !strcmp(name, ".end") || !strcmp(name, ".que") ||
        !strcmp(name, ".cat") || !strcmp(name, ".phs") || !strcmp(name, ".mul") || !strcmp(name, ".mu5"));
}

static const char *migration_folder(const char *name, bool legacy)
{
    if (!strcmp(name, "archiv.dat") || !strcmp(name, "fund-id.dat") ||
        !strcmp(name, "archiv.tmp") || !strcmp(name, "offen.dat") || !strcmp(name, "abschluss.dat")) return "Archiv";
    if (!strcmp(name, "ziel.dat") || !strcmp(name, "kurzliste.dat") ||
        hunt_filename(name)) return "Jagden";
    if (legacy) return NULL;
    if (!strcmp(name, "geraet.txt") || !strcmp(name, "geraet.tmp") ||
        !strcmp(name, "zaehlung.dat") || !strcmp(name, "multihunt.dat") || !strcmp(name, "auto-ziel.dat") ||
        !strcmp(name, "softreset.dat") || !strcmp(name, "ap-warnung.dat") ||
        !strcmp(name, "verzweifler-warnung.dat") || !strcmp(name, "legenden-hinweise.dat"))
        return "Einstellungen";
    if (!strcmp(name, "importfehler.txt") || !strcmp(name, "import-staging.tmp")) return "Import";
    if (!strcmp(name, "jagdexport.tmp")) return "Export";
    const size_t len = strlen(name);
    if (len > 4 && !strcmp(name + len - 4, ".bak")) return "Sicherungen";
    if (!strcmp(name, "archiv-auto.tmp")) return "Sicherungen";
    return NULL;
}

static FS_Path migration_path(u16 *out, const char *prefix, const u16 *name, unsigned length)
{
    unsigned i = 0;
    while (*prefix) out[i++] = *prefix++;
    memcpy(out + i, name, length * sizeof(u16));
    out[i + length] = 0;
    return (FS_Path){PATH_UTF16, (i + length + 1) * sizeof(u16), out};
}

static bool migrate_entry(const FS_DirectoryEntry *entry, bool legacy, bool *moved)
{
    if (entry->attributes & FS_ATTRIBUTE_DIRECTORY) return true;
    char name[sizeof entry->name / sizeof entry->name[0]];
    unsigned n = 0;
    while (n < sizeof name && entry->name[n]) {
        u16 c = entry->name[n];
        name[n++] = c >= 'A' && c <= 'Z' ? c + 32 : c < 128 ? c : '?';
    }
    if (n == sizeof name || !n) return true;
    name[n] = 0;
    const char *folder = migration_folder(name, legacy);
    const bool txt = !legacy && n > 4 && !strcmp(name + n - 4, ".txt") && !folder;
    if (!folder && !txt) return true;
    u16 from[512], to[512];
    const FS_Path source = migration_path(from, legacy ? LEGACY_DIRECTORY : DATA_PATH(""), entry->name, n);
    if (txt) {
        Handle file;
        if (R_FAILED(FSUSER_OpenFile(&file, archive, source, FS_OPEN_READ, 0))) return false;
        char header[24] = {0};
        u32 read = 0;
        const Result result = FSFILE_Read(file, &read, 0, header, sizeof header - 1);
        if (R_FAILED(FSFILE_Close(file)) || R_FAILED(result)) return false;
        header[strcspn(header, "\r\n")] = 0;
        if (strcmp(header, "SHINYHELFER-ARCHIV-3") && strcmp(header, "SHINYHELFER-ARCHIV-4") &&
            strcmp(header, "SHINYHELFER-ARCHIV-5") && strcmp(header, "SHINYHELFER-ARCHIV-6")) return true;
        folder = "Export";
    }
    char prefix[96];
    snprintf(prefix, sizeof prefix, "%s%s/", DATA_PATH(""), folder);
    for (unsigned i = 1; i < 10000; ++i) {
        FS_Path destination = migration_path(to, prefix, entry->name, n);
        if (i > 1) {
            char suffix[16];
            snprintf(suffix, sizeof suffix, "-%u.txt", i);
            const unsigned start = strlen(prefix) + n - 4;
            if (n - 4 + strlen(suffix) >= sizeof name) return false;
            for (unsigned j = 0; j <= strlen(suffix); ++j) to[start+j] = suffix[j];
            destination.size = (start + strlen(suffix) + 1) * sizeof(u16);
        }
        bool exists;
        if (!file_exists(destination, &exists)) return false;
        if (exists) {
            if (!txt) return true;
            continue;
        }
        if (R_FAILED(FSUSER_RenameFile(archive, source, archive, destination))) return false;
        *moved = true;
        return true;
    }
    return false;
}

static bool migrate_directory(FS_Path path, bool legacy)
{
    // Reopen after each pass: FAT directory offsets may change during renames.
    bool moved;
    do {
        moved = false;
        Handle dir;
        if (R_FAILED(FSUSER_OpenDirectory(&dir, archive, path))) return false;
        FS_DirectoryEntry entry;
        u32 read;
        Result result;
        bool ok = true;
        while (R_SUCCEEDED(result = FSDIR_Read(dir, &read, 1, &entry)) && read) {
            if (!migrate_entry(&entry, legacy, &moved)) { ok = false; break; }
        }
        if (R_FAILED(FSDIR_Close(dir)) || R_FAILED(result) || !ok) return false;
    } while (moved);
    return true;
}

static bool prepare_data_directory(void)
{
    const char *folders[] = {DATA_DIRECTORY, DATA_PATH("Archiv"), DATA_PATH("Sicherungen"),
        DATA_PATH("Export"), DATA_PATH("Import"), DATA_PATH("Jagden"), DATA_PATH("Einstellungen")};
    for (unsigned i = 0; i < sizeof folders / sizeof *folders; ++i) {
        const FS_Path path = fsMakePath(PATH_ASCII, folders[i]);
        FSUSER_CreateDirectory(archive, path, 0);
        Handle dir;
        if (R_FAILED(FSUSER_OpenDirectory(&dir, archive, path)) || R_FAILED(FSDIR_Close(dir))) return false;
    }
    char legacy[sizeof LEGACY_DIRECTORY];
    memcpy(legacy, LEGACY_DIRECTORY, sizeof legacy);
    legacy[sizeof legacy - 2] = 0;
    return migrate_directory(path_for(DATA_DIRECTORY, sizeof DATA_DIRECTORY), false) &&
           migrate_directory(fsMakePath(PATH_ASCII, legacy), true) && recover_archive();
}

static bool load_record_matching(FS_Path path, u32 *sequence, u32 *value,
                                 u32 magic, u32 mask, u32 *found_magic)
{
    Handle file;
    Result result = FSUSER_OpenFile(&file, archive, path, FS_OPEN_READ, 0);
    if (R_FAILED(result))
        return R_SUMMARY(result) == RS_NOTFOUND;

    struct CounterRecord records[2] = {0};
    u32 bytes = 0;
    result = FSFILE_Read(file, &bytes, 0, records, sizeof records);
    FSFILE_Close(file);
    if (R_FAILED(result)) return false;

    bool valid = false;
    for (unsigned i = 0; i < bytes / sizeof records[0]; ++i) {
        const struct CounterRecord *record = &records[i];
        if ((record->magic & mask) != magic || checksum(record) != record->check) continue;
        if (!valid || (s32)(record->sequence - *sequence) > 0) {
            *sequence = record->sequence;
            *value = record->value;
            if (found_magic) *found_magic = record->magic;
            valid = true;
        }
    }
    if (valid) return true;
    const u8 *contents = (const u8 *)records;
    for (unsigned i = 0; i < bytes; ++i)
        if (contents[i] != 0) return false;
    return true;
}

static bool load_record(FS_Path path, u32 *sequence, u32 *value)
{
    return load_record_matching(path, sequence, value, COUNTER_MAGIC, UINT32_MAX, NULL);
}

static bool save_recent_hunts(const u32 *keys)
{
    Handle file;
    if (R_FAILED(FSUSER_OpenFile(&file, archive, path_for(RECENT_PATH, sizeof RECENT_PATH),
                                 FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) return false;
    u32 written = 0;
    const Result result = FSFILE_Write(file, &written, 0, keys, sizeof recent_keys, FS_WRITE_FLUSH);
    const Result closed = FSFILE_Close(file);
    if (R_FAILED(result) || R_FAILED(closed) || written != sizeof recent_keys) return false;
    for (unsigned i = 0; i < RECENT_HUNT_LIMIT; ++i) recent_keys[i] = keys[i];
    return true;
}

static bool remember_hunt(u32 key)
{
    if (!key || recent_keys[0] == key) return true;
    u32 keys[RECENT_HUNT_LIMIT];
    unsigned next = 1;
    keys[0] = key;
    for (unsigned i = 0; i < RECENT_HUNT_LIMIT && next < RECENT_HUNT_LIMIT; ++i)
        if (recent_keys[i] && recent_keys[i] != key) keys[next++] = recent_keys[i];
    while (next < RECENT_HUNT_LIMIT) keys[next++] = 0;
    return save_recent_hunts(keys);
}

static bool forget_recent_hunt(u32 key)
{
    u32 keys[RECENT_HUNT_LIMIT];
    unsigned next = 0;
    for (unsigned i = 0; i < RECENT_HUNT_LIMIT; ++i)
        if (recent_keys[i] && recent_keys[i] != key) keys[next++] = recent_keys[i];
    while (next < RECENT_HUNT_LIMIT) keys[next++] = 0;
    return save_recent_hunts(keys);
}

enum HuntProgress { PROGRESS_LEGACY, PROGRESS_OPEN, PROGRESS_COMPLETED, PROGRESS_CLEARED };

static FS_Path progress_path(u32 key, char *buffer)
{
    const FS_Path path = hunt_path(key, buffer);
    const char *original = path.data;
    for (u32 i = 0; i < path.size; ++i) buffer[i] = original[i];
    buffer[path.size - 4] = 'e';
    buffer[path.size - 3] = 'n';
    buffer[path.size - 2] = 'd';
    return path_for(buffer, path.size);
}

static FS_Path phase_path(u32 key, char *buffer)
{
    const FS_Path path = progress_path(key, buffer);
    buffer[path.size - 4] = 'p';
    buffer[path.size - 3] = 'h';
    buffer[path.size - 2] = 's';
    return path;
}

static FS_Path multi_path(u32 key, char *buffer)
{
    const FS_Path path = progress_path(key, buffer);
    buffer[path.size - 4] = 'm';
    buffer[path.size - 3] = 'u';
    buffer[path.size - 2] = 'l';
    return path;
}

static u32 hash_bytes(const void *data, unsigned length)
{
    const u8 *bytes = data;
    u32 hash = 2166136261u;
    for (unsigned i = 0; i < length; ++i)
        hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

// A confirmed catch is distinct from a running battle counter. Each hunt
// has its own checksummed record, including zero-ball catches and gender.
#define CATCH_PRESENT (1u << 16)
#define CATCH_DETAILS (1u << 17)
#define CATCH_SHINY (1u << 18)
#define CATCH_PAUSED (1u << 19)
static bool skipped_ball;
static bool recover_hunt_action(void);
struct CatchDetails {
    u64 time;
    u32 encounters, multi, zone, has_multi, sequence, check;
};
struct PendingCatch { u32 record; struct CatchDetails details; };
static struct PendingCatch pending_catch;
static atomic_bool pending_shiny;
static u32 multi_total(struct MultiProgress progress, u32 encounters);
static FS_Path catch_path(u32 key, char *buffer)
{
    const FS_Path path = progress_path(key, buffer);
    buffer[path.size - 4] = 'c';
    buffer[path.size - 3] = 'a';
    buffer[path.size - 2] = 't';
    return path;
}
// The original .cat pair remains the commit marker. Store the corresponding
// details in the same alternating slot first, so an interrupted write leaves
// the previous committed catch readable.
static u64 details_offset(u32 sequence)
{
    return 2 * sizeof(struct CounterRecord) + ((sequence & 1u) ? 0 : sizeof(struct CatchDetails));
}

static bool catch_read(u32 key, struct PendingCatch *value)
{
    char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
    const FS_Path path = catch_path(key, buffer);
    u32 sequence = 0;
    *value = (struct PendingCatch){0};
    if (!load_record(path, &sequence, &value->record)) return false;
    const u32 record = value->record;
    if (!record) return true;
    if (!(record & CATCH_PRESENT) || (record & ~0xfffffu)) return false;
    if (!(record & CATCH_DETAILS)) return !(record & CATCH_SHINY);
    Handle file;
    if (R_FAILED(FSUSER_OpenFile(&file, archive, path, FS_OPEN_READ, 0))) return false;
    struct CatchDetails *d = &value->details;
    u32 bytes = 0;
    const Result result = FSFILE_Read(file, &bytes, details_offset(sequence), d, sizeof *d);
    return R_SUCCEEDED(FSFILE_Close(file)) && R_SUCCEEDED(result) && bytes == sizeof *d &&
        d->sequence == sequence && d->has_multi <= 1 && (d->has_multi || !d->multi) &&
        d->check == hash_bytes(d, offsetof(struct CatchDetails, check)) &&
        (!d->zone || find_location_name(ultra_sun ? 1 : 2, d->zone));
}

static bool catch_write(u32 key, struct PendingCatch value)
{
    char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
    u32 sequence = 0, previous = 0;
    const FS_Path path = catch_path(key, buffer);
    if (!load_record(path, &sequence, &previous)) return false;
    if (value.record & CATCH_DETAILS) {
        struct CatchDetails *d = &value.details;
        d->sequence = sequence + 1;
        d->check = hash_bytes(d, offsetof(struct CatchDetails, check));
        Handle file;
        if (R_FAILED(FSUSER_OpenFile(&file, archive, path, FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) return false;
        u64 size = 0;
        const u64 required = 2 * (sizeof(struct CounterRecord) + sizeof *d);
        bool ok = R_SUCCEEDED(FSFILE_GetSize(file, &size)) &&
                  (size >= required || R_SUCCEEDED(FSFILE_SetSize(file, required)));
        u32 written = 0;
        if (ok) ok = R_SUCCEEDED(FSFILE_Write(file, &written, details_offset(d->sequence),
                                      d, sizeof *d, FS_WRITE_FLUSH)) && written == sizeof *d;
        if (R_FAILED(FSFILE_Close(file)) || !ok) return false;
    } else if (previous == value.record) return true;
    return save_record(path, &sequence, value.record);
}

static void catch_apply(u32 key, struct PendingCatch value)
{
    pending_catch = value;
    const u32 record = value.record;
    const bool present = (record & CATCH_PRESENT) != 0;
    atomic_store(&pending_shiny, (record & CATCH_SHINY) != 0);
    atomic_store(&ball_catch_target, present ? key : 0);
    atomic_store(&ball_catch_count, present ? record & BALL_COUNT_MAX : 0);
    atomic_store(&ball_catch_gender, present ? (record >> 14) & 3u : GENDER_UNKNOWN);
    atomic_store(&balls, present ? record & BALL_COUNT_MAX : 0);
    atomic_store(&ball_current_target_caught, false);
    atomic_store(&ball_current_caught, false);
}

// The .cat file holds the oldest catch. Additional catches are appended
// to the same hunt's queue. The two counter slots hold the read position.
struct QueueEntry { struct PendingCatch pending; u32 check; };
static FS_Path queue_path(u32 key, char *buffer)
{
    FS_Path path = catch_path(key, buffer);
    memcpy(buffer + path.size - 4, "que", 3);
    return path;
}

static bool queue_next(u32 key, struct PendingCatch *value, u32 *position, bool append)
{
    char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
    const FS_Path path = queue_path(key, buffer);
    u32 seq = 0, first = 0;
    if (!load_record(path, &seq, &first)) return false;
    Handle file;
    const Result open = FSUSER_OpenFile(&file, archive, path,
        append ? FS_OPEN_READ | FS_OPEN_WRITE | FS_OPEN_CREATE : FS_OPEN_READ, 0);
    if (R_FAILED(open)) return !append && R_SUMMARY(open) == RS_NOTFOUND;
    const u64 header = 2 * sizeof(struct CounterRecord);
    u64 length = 0;
    bool ok = R_SUCCEEDED(FSFILE_GetSize(file, &length));
    if (ok && length < header && append) {
        ok = R_SUCCEEDED(FSFILE_SetSize(file, header));
        length = header;
    }
    const u64 offset = header + (u64)first * sizeof(struct QueueEntry);
    struct QueueEntry entry = {0};
    u32 bytes = 0;
    if (ok && append) {
        if (length < offset || (length - header) % sizeof entry) ok = false;
        entry.pending = *value;
        entry.check = hash_bytes(&entry, offsetof(struct QueueEntry, check));
        if (ok) ok = R_SUCCEEDED(FSFILE_Write(file, &bytes, length, &entry, sizeof entry,
                                              FS_WRITE_FLUSH)) && bytes == sizeof entry;
    } else if (ok && length > offset) {
        ok = R_SUCCEEDED(FSFILE_Read(file, &bytes, offset, &entry, sizeof entry)) &&
            bytes == sizeof entry && entry.check == hash_bytes(&entry, offsetof(struct QueueEntry, check)) &&
            (entry.pending.record & CATCH_SHINY) && first < UINT32_MAX;
        if (ok) {
            *value = entry.pending;
            *position = first + 1;
        }
    }
    return R_SUCCEEDED(FSFILE_Close(file)) && ok;
}

bool counter_queue_waiting(void)
{
    struct PendingCatch next = {0};
    u32 pos = 0;
    return counter_target() && queue_next(counter_target(), &next, &pos, false) && pos;
}

static bool catch_flush(void)
{
    if (!atomic_load(&catch_save_error)) return true;
    const u32 key = counter_target();
    const bool ok = key && catch_write(key, pending_catch);
    atomic_store(&catch_save_error, !ok);
    return ok;
}

bool counter_pending_shiny(void) { return atomic_load(&pending_shiny); }
bool counter_paused_throw(void) { return skipped_ball; }
bool counter_pending_paused(void) { return (pending_catch.record & CATCH_PAUSED) != 0; }

static bool pending_find_locked(struct ShinyFind *find)
{
    if (!(pending_catch.record & CATCH_DETAILS) || counter_target() != atomic_load(&ball_catch_target))
        return false;
    const struct CatchDetails d = pending_catch.details;
    *find = (struct ShinyFind){.target = counter_target(), .encounters = d.encounters,
        .balls = atomic_load(&ball_catch_count), .gender = atomic_load(&ball_catch_gender),
        .has_multi = d.has_multi, .multi = d.multi, .time = d.time, .zone = d.zone,
        .edition = ultra_sun ? 1 : 2};
    return true;
}

bool counter_pending_find(struct ShinyFind *find)
{
    LightLock_Lock(&counter_lock);
    const bool ok = pending_find_locked(find);
    LightLock_Unlock(&counter_lock);
    return ok;
}

static void correct_catch_count(bool multi, u32 value)
{
    if (!(pending_catch.record & CATCH_DETAILS)) return;
    if (multi) {
        pending_catch.details.has_multi = true;
        pending_catch.details.multi = value;
    } else pending_catch.details.encounters = value;
    atomic_store(&catch_save_error, !catch_write(counter_target(), pending_catch));
}

bool counter_catch_save_failed(void) { return atomic_load(&catch_save_error); }

static bool valid_multi_config(u32 value)
{
    return !(value & ~0x177u) && (value & 7u) < 6 && ((value >> 4) & 7u) < 6;
}

static struct MultihuntSettings unpack_multi(u32 value)
{
    const u8 multiplier = (value & 7u) + 1;
    const u8 device = ((value >> 4) & 7u) + 1;
    return (struct MultihuntSettings){(value & 0x100u) != 0,
                                     multiplier, device > multiplier ? multiplier : device};
}

static u32 pack_multi(struct MultihuntSettings settings)
{
    return (settings.multiplier - 1u) | ((settings.device - 1u) << 4) |
           (settings.enabled ? 0x100u : 0);
}

static bool valid_settings(struct MultihuntSettings settings)
{
    return settings.multiplier && settings.multiplier <= 6 && settings.device &&
           settings.device <= settings.multiplier;
}

static u32 bounded_multi(s64 value)
{
    return value <= 0 ? 0 : value > UINT32_MAX ? UINT32_MAX : (u32)value;
}

static u32 multi_total(struct MultiProgress progress, u32 encounters)
{
    const struct MultihuntSettings config = unpack_multi(progress.config);
    const s64 delta = (s64)encounters - progress.anchor;
    if (!progress.started) return 0;
    if (!config.enabled) return bounded_multi(progress.base + delta);
    if (progress.boundary && delta == 0) return progress.base;
    const s64 step = delta * config.multiplier;
    return bounded_multi(progress.base + step -
                         (progress.boundary ? config.multiplier - config.device : 0));
}

static bool multi_adjustment(u32 key, s64 *adjustment, bool write)
{
    char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
    const FS_Path path = multi_path(key, buffer);
    u32 sequence = 0, magnitude_low = 0, magic = MULTI_RECORD_MAGIC;
    if (!load_record_matching(path, &sequence, &magnitude_low, MULTI_RECORD_MAGIC, ~15u, &magic))
        return false;
    const s64 magnitude = ((s64)(magic & 7u) << 32) + magnitude_low;
    const s64 previous = magic & 8u ? -magnitude : magnitude;
    if (!write) {
        *adjustment = previous;
        return true;
    }
    if (*adjustment == previous) return true;
    const u64 next = *adjustment < 0 ? (u64)-*adjustment : (u64)*adjustment;
    magic = MULTI_RECORD_MAGIC | (u32)(next >> 32) | (*adjustment < 0 ? 8u : 0);
    return save_record_with_magic(path, &sequence, (u32)next, magic);
}

// Two checksummed slots keep a prior basis intact if a write is interrupted.
struct MultiDisk { u32 sequence, flags, anchor, base, check; };
#define MULTI_DISK_MAGIC 0x4d550000u

static u32 multi_disk_check(struct MultiDisk record)
{
    u32 hash = (record.sequence ^ record.flags) * 16777619u;
    hash = (hash ^ record.anchor) * 16777619u;
    return (hash ^ record.base) * 16777619u;
}

static bool multi_progress(u32 key, u32 encounters, struct MultiProgress *progress, bool write)
{
    char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
    FS_Path path = multi_path(key, buffer);
    buffer[path.size - 2] = '5';
    struct MultiDisk slots[2] = {{0}};
    Handle file;
    u32 read = 0, sequence = 0;
    const Result opened = FSUSER_OpenFile(&file, archive, path, FS_OPEN_READ, 0);
    if (R_SUCCEEDED(opened)) {
        const Result result = FSFILE_Read(file, &read, 0, slots, sizeof slots);
        FSFILE_Close(file);
        if (R_FAILED(result)) return false;
    } else if (R_SUMMARY(opened) != RS_NOTFOUND) return false;

    bool found = false;
    struct MultiProgress saved = {0};
    for (unsigned i = 0; i < read / sizeof slots[0]; ++i) {
        const struct MultiDisk disk = slots[i];
        if ((disk.flags & ~0x777u) != MULTI_DISK_MAGIC ||
            !valid_multi_config(disk.flags & 0x177u) || disk.check != multi_disk_check(disk))
            continue;
        if (found && (s32)(disk.sequence - sequence) <= 0) continue;
        found = true;
        sequence = disk.sequence;
        saved = (struct MultiProgress){disk.flags & 0x177u, disk.anchor, disk.base,
                                       disk.flags & 0x200u, disk.flags & 0x400u};
    }
    if (read && !found) {
        const u8 *bytes = (const u8 *)slots;
        for (u32 i = 0; i < read; ++i) if (bytes[i]) return false;
    }
    if (!write) {
        if (found) *progress = saved;
        else {
            const u32 defaults = atomic_load(&multihunt_config);
            const struct MultihuntSettings config = unpack_multi(defaults);
            s64 adjustment = 0;
            if (!multi_adjustment(key, &adjustment, false)) return false;
            const s64 legacy = encounters ? (s64)(encounters - 1) * config.multiplier + config.device : 0;
            *progress = (struct MultiProgress){defaults, 0, 0, config.enabled || adjustment, true};
            if (adjustment) {
                progress->base = bounded_multi(legacy + adjustment);
                progress->anchor = encounters;
                progress->boundary = false;
            }
        }
        return true;
    }
    if (found && saved.config == progress->config && saved.anchor == progress->anchor &&
        saved.base == progress->base && saved.started == progress->started &&
        saved.boundary == progress->boundary) return true;
    if (R_FAILED(FSUSER_OpenFile(&file, archive, path, FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) return false;
    u64 length = 0;
    bool ok = R_SUCCEEDED(FSFILE_GetSize(file, &length)) &&
        (length >= sizeof slots || R_SUCCEEDED(FSFILE_SetSize(file, sizeof slots)));
    struct MultiDisk disk = {sequence + 1,
        MULTI_DISK_MAGIC | progress->config | (progress->started ? 0x200u : 0) |
            (progress->boundary ? 0x400u : 0), progress->anchor, progress->base, 0};
    disk.check = multi_disk_check(disk);
    u32 written = 0;
    if (ok) ok = R_SUCCEEDED(FSFILE_Write(file, &written, disk.sequence & 1 ? 0 : sizeof disk,
                                          &disk, sizeof disk, FS_WRITE_FLUSH)) && written == sizeof disk;
    return R_SUCCEEDED(FSFILE_Close(file)) && ok;
}

struct MultihuntSettings multihunt_settings(void)
{
    LightLock_Lock(&counter_lock);
    const u32 value = counter_target() ? active_multi.config : atomic_load(&multihunt_config);
    LightLock_Unlock(&counter_lock);
    return unpack_multi(value);
}

u32 counter_display_encounters(void)
{
    LightLock_Lock(&counter_lock);
    const u32 value = active_multi.started ? multi_total(active_multi, counter_get()) : counter_get();
    LightLock_Unlock(&counter_lock);
    return value;
}

bool counter_has_multi(void)
{
    LightLock_Lock(&counter_lock);
    const bool value = counter_target() && active_multi.started;
    LightLock_Unlock(&counter_lock);
    return value;
}

static u32 multi_round_end(struct MultiProgress progress, u32 encounters)
{
    const struct MultihuntSettings config = unpack_multi(progress.config);
    const u32 total = multi_total(progress, encounters);
    if (!config.enabled || !progress.started || (progress.boundary && encounters <= progress.anchor))
        return total;
    return bounded_multi((s64)total + config.multiplier - config.device);
}

u32 counter_multi_round_end(void)
{
    LightLock_Lock(&counter_lock);
    const u32 value = counter_target() ? multi_round_end(active_multi, counter_get()) : 0;
    LightLock_Unlock(&counter_lock);
    return value;
}

static bool save_multi_default(u32 config)
{
    if (config == atomic_load(&multihunt_config)) return true;
    if (!save_record(path_for(MULTIHUNT_PATH, sizeof MULTIHUNT_PATH), &multihunt_generation, config)) return false;
    atomic_store(&multihunt_config, config);
    return true;
}
static bool save_active_multi(u32 key, u32 encounters, struct MultiProgress next)
{
    const u32 previous = atomic_load(&multihunt_config);
    if (!save_multi_default(next.config)) return false;
    if (!multi_progress(key, encounters, &next, true)) {
        save_multi_default(previous);
        return false;
    }
    active_multi = next;
    return true;
}

bool multihunt_configure(struct MultihuntSettings settings)
{
    if (!valid_settings(settings)) return false;
    LightLock_Lock(&counter_lock);
    const u32 key = counter_target();
    const u32 encounters = counter_get();
    const u32 config = pack_multi(settings);
    bool ok = storage_ready;
    if (ok && key) {
        struct MultiProgress changed = active_multi;
        if (unpack_multi(changed.config).enabled && changed.config != config) {
            changed.base = multi_round_end(changed, encounters);
            changed.anchor = encounters;
            changed.boundary = settings.enabled;
        }
        changed.config = config;
        ok = save_active_multi(key, encounters, changed);
    } else if (ok) {
        ok = save_multi_default(config);
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

bool counter_multi_rebase(u32 key, struct MultihuntSettings settings, u32 base)
{
    if (!key || !valid_settings(settings)) return false;
    LightLock_Lock(&counter_lock);
    const u32 encounters = counter_get();
    struct MultiProgress next = {pack_multi(settings), encounters, base, true, settings.enabled};
    const bool ok = storage_ready && key == counter_target() && save_active_multi(key, encounters, next);
    LightLock_Unlock(&counter_lock);
    return ok;
}

u32 counter_multi(void)
{
    LightLock_Lock(&counter_lock);
    const u32 value = counter_target() ? multi_total(active_multi, counter_get()) : 0;
    LightLock_Unlock(&counter_lock);
    return value;
}

bool counter_edit_multi(u32 key, u32 value)
{
    if (!valid_target(key)) return false;
    LightLock_Lock(&counter_lock);
    const bool active = key == counter_target();
    char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
    u32 encounters = active ? counter_get() : 0, generation = 0;
    bool ok = storage_ready &&
        (active || load_record(hunt_path(key, buffer), &generation, &encounters));
    struct MultiProgress progress = active_multi;
    if (ok && !active) ok = multi_progress(key, encounters, &progress, false);
    if (ok) {
        const bool at_boundary = progress.boundary && progress.anchor == encounters;
        progress.anchor = encounters;
        progress.base = value;
        progress.started = true;
        progress.boundary = at_boundary;
        ok = multi_progress(key, encounters, &progress, true);
    }
    if (ok && active) {
        active_multi = progress;
        correct_catch_count(true, value);
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

static atomic_uint active_phases;

u32 counter_phase_count(void) { return atomic_load(&active_phases); }

static bool phase_value(u32 key, u32 *sequence, u32 *value, bool write)
{
    char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
    const FS_Path path = phase_path(key, buffer);
    return write ? save_record(path, sequence, *value) : load_record(path, sequence, value);
}

bool counter_can_edit_phases(void)
{
    const u32 key = counter_target();
    return key && (hunt_method(key) == HUNT_WILD || hunt_method(key) == HUNT_SOS);
}

bool counter_set_phases(u32 value)
{
    LightLock_Lock(&counter_lock);
    const u32 key = counter_target();
    u32 sequence = 0, previous = 0;
    const bool saved = counter_can_edit_phases() && storage_ready && value <= PHASE_MAX &&
        phase_value(key, &sequence, &previous, false) &&
        (previous == value || phase_value(key, &sequence, &value, true));
    if (saved) atomic_store(&active_phases, value);
    atomic_store(&save_status, saved ? COUNTER_SAVED : COUNTER_WRITE_ERROR);
    LightLock_Unlock(&counter_lock);
    return saved;
}

u32 counter_add_phase(u32 key)
{
    LightLock_Lock(&counter_lock);
    u32 value = 0, sequence = 0;
    if (key && key == counter_target() && storage_ready &&
        phase_value(key, &sequence, &value, false) && value < PHASE_MAX) {
        ++value;
        if (phase_value(key, &sequence, &value, true)) atomic_store(&active_phases, value);
        else value = 0;
    } else value = 0;
    if (!value) atomic_store(&save_status, COUNTER_WRITE_ERROR);
    LightLock_Unlock(&counter_lock);
    return value;
}

// Each title keeps a journal of local, counted encounters. Both journals
// are added for the device total. Neither is distributed with the archive.
#define STATS_MAGIC 0x53540000u
#define STATS_PATH DATA_PATH("Einstellungen/Statistik.dat")
static u32 stats_sequence, stats_day, stats_count;
static bool stats_saved;

static bool load_stats(FS_Path path, u32 *sequence, u32 *count, u32 *day)
{
    u32 magic = 0;
    if (!load_record_matching(path, sequence, count, STATS_MAGIC, 0xffff0000u, &magic)) return false;
    *day = magic & 0xffffu;
    return !magic || *day;
}

static void init_stats(void)
{
    const FS_Path path = path_for(STATS_PATH, sizeof STATS_PATH);
    stats_saved = load_stats(path, &stats_sequence, &stats_count, &stats_day);
    if (!stats_saved || stats_day) return;
    const u64 day = osGetTime() / 86400000ULL;
    if (!day || day > 0xffffu) {
        stats_saved = false;
        return;
    }
    stats_day = (u32)day;
    stats_saved = save_record_with_magic(path, &stats_sequence, 0, STATS_MAGIC | stats_day);
}

static void add_stats(u32 count)
{
    if (!count || !stats_saved) return;
    if (count > UINT32_MAX - stats_count) {
        stats_saved = false;
        return;
    }
    stats_count += count;
    stats_saved = save_record_with_magic(path_for(STATS_PATH, sizeof STATS_PATH),
                                         &stats_sequence, stats_count, STATS_MAGIC | stats_day);
}

bool counter_device_stats(u64 *total, u64 *start)
{
    const char *path = ultra_sun ? MOON_DIRECTORY "Shinyhelfer/Einstellungen/Statistik.dat"
                                 : SUN_DIRECTORY "Shinyhelfer/Einstellungen/Statistik.dat";
    u32 sequence = 0, count = 0, day = 0;
    LightLock_Lock(&counter_lock);
    const bool ok = stats_saved && load_stats(fsMakePath(PATH_ASCII, path), &sequence, &count, &day);
    if (ok) {
        *total = (u64)stats_count + count;
        *start = (u64)(day && day < stats_day ? day : stats_day) * 86400000ULL;
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

void counter_init(void)
{
    LightLock_Init(&counter_lock);
    initialized = true;
    atomic_store(&active_key, 144);
    const FS_Path empty = { PATH_EMPTY, 1, "" };
    if (R_SUCCEEDED(srvInit()) && R_SUCCEEDED(fsInit()) &&
        R_SUCCEEDED(FSUSER_OpenArchive(&archive, ARCHIVE_SDMC, empty)) && prepare_data_directory()) {
        u32 key = 144;
        if (load_record(path_for(TARGET_PATH, sizeof TARGET_PATH), &selection_generation, &key)) {
            if (!key || valid_target(key)) atomic_store(&active_key, key);
            char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
            u32 value = 0;
            storage_ready = !counter_target() || load_record(hunt_path(counter_target(), buffer), &generation, &value);
            u32 phases = 0, phase_sequence = 0;
            if (counter_target() && phase_value(counter_target(), &phase_sequence, &phases, false))
                atomic_store(&active_phases, phases);
            atomic_store(&counter_value, value);
            u32 multi_config = 0;
            if (load_record(path_for(MULTIHUNT_PATH, sizeof MULTIHUNT_PATH),
                            &multihunt_generation, &multi_config) && valid_multi_config(multi_config))
                atomic_store(&multihunt_config, multi_config);
            if (counter_target() && storage_ready) {
                if (multi_progress(counter_target(), value, &active_multi, false))
                    save_multi_default(active_multi.config);
                struct PendingCatch catch_record = {0};
                if (catch_read(counter_target(), &catch_record)) catch_apply(counter_target(), catch_record);
                else {
                    atomic_store(&catch_save_error, true);
                    storage_ready = false;
                }
            }
            u32 paused = 0;
            if (load_record(path_for(COUNTING_PATH, sizeof COUNTING_PATH), &counting_generation, &paused))
                atomic_store(&counting_paused, paused == 1);
            Handle file;
            const Result recent_opened = FSUSER_OpenFile(&file, archive, path_for(RECENT_PATH, sizeof RECENT_PATH),
                                                        FS_OPEN_READ, 0);
            if (R_SUCCEEDED(recent_opened)) {
                u32 read = 0;
                if (R_FAILED(FSFILE_Read(file, &read, 0, recent_keys, sizeof recent_keys)) ||
                    read != sizeof recent_keys)
                    for (unsigned i = 0; i < RECENT_HUNT_LIMIT; ++i) recent_keys[i] = 0;
                FSFILE_Close(file);
                for (unsigned i = 0; i < RECENT_HUNT_LIMIT; ++i)
                    if (!valid_target(recent_keys[i])) recent_keys[i] = 0;
            }
            if (storage_ready && R_SUMMARY(recent_opened) == RS_NOTFOUND) remember_hunt(counter_target());
            u32 automatic = 0;
            if (load_record(path_for(AUTO_PATH, sizeof AUTO_PATH), &auto_generation, &automatic) &&
                !counter_target() && (automatic == HUNT_SOS + 1 || automatic == HUNT_WILD + 1 ||
                automatic == HUNT_LEGEND + 1 || automatic == HUNT_BEAST + 1))
                atomic_store(&auto_method, automatic);
            if (storage_ready && !recover_hunt_action()) storage_ready = false;
        }
    }
    if (storage_ready) init_stats();
    atomic_store(&save_status, storage_ready ? COUNTER_SAVED : COUNTER_LOAD_ERROR);
}

static bool save_record(FS_Path path, u32 *sequence, u32 value)
{
    return save_record_with_magic(path, sequence, value, COUNTER_MAGIC);
}

static bool save_record_with_magic(FS_Path path, u32 *sequence, u32 value, u32 magic)
{
    Handle file;
    if (R_FAILED(FSUSER_OpenFile(&file, archive, path,
                                 FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) return false;

    u64 size = 0;
    if (R_FAILED(FSFILE_GetSize(file, &size)) ||
        (size < 2 * sizeof(struct CounterRecord) &&
         R_FAILED(FSFILE_SetSize(file, 2 * sizeof(struct CounterRecord))))) {
        FSFILE_Close(file);
        return false;
    }

    struct CounterRecord record = {magic, *sequence + 1, value, 0};
    record.check = checksum(&record);
    const u64 offset = (record.sequence & 1u) ? 0 : sizeof record;
    u32 written = 0;
    const Result result = FSFILE_Write(file, &written, offset, &record, sizeof record, FS_WRITE_FLUSH);
    const Result closed = FSFILE_Close(file);
    if (R_FAILED(result) || written != sizeof record || R_FAILED(closed)) return false;
    *sequence = record.sequence;
    return true;
}

static bool store_auto(u32 method)
{
    if (atomic_load(&auto_method) == method) return true;
    if (!save_record(path_for(AUTO_PATH, sizeof AUTO_PATH), &auto_generation, method)) return false;
    atomic_store(&auto_method, method);
    return true;
}

static void set_locked(u32 value)
{
    atomic_store(&counter_value, value);
    if (storage_ready) {
        char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
        const FS_Path path = hunt_path(counter_target(), buffer);
        atomic_store(&save_status, save_record(path, &generation, value) ? COUNTER_SAVED : COUNTER_WRITE_ERROR);
    }
}

// The combat hooks record eligible encounters even before a hunt is chosen.
// Keep the counting history separate from the 32 opponents used for capture IDs.
struct BattleOpponent {
    u16 species;
    u8 form, gender;
    bool counted;
};
struct BattleCredit {
    u32 target, helpers;
    bool field;
};
static struct {
    struct BattleOpponent first, helpers[256];
    struct BattleCredit credits[32];
    u32 field, calls, used;
    bool ordinary, uncertain;
} battle;

static struct BattleCredit *battle_credit(u32 key, bool create)
{
    for (unsigned i = 0; i < battle.used; ++i)
        if (battle.credits[i].target == key) return &battle.credits[i];
    if (!create || battle.used == sizeof battle.credits / sizeof *battle.credits) return NULL;
    struct BattleCredit *credit = &battle.credits[battle.used++];
    *credit = (struct BattleCredit){.target = key};
    return credit;
}

static bool field_matches(u32 key, u32 field, bool ordinary, struct BattleOpponent mon)
{
    const enum HuntMethod method = hunt_method(key);
    if (!key || !mon.counted) return false;
    if (method == HUNT_WILD) return ordinary;
    return (method == HUNT_LEGEND || (method == HUNT_STATIC && field == (key & HUNT_KEY_MASK))) &&
           hunt_matches(key, mon.species, mon.form, mon.gender);
}

static u32 battle_delta(u32 key, bool *uncertain)
{
    if (!key || !counting_enabled()) return 0;
    const struct BattleCredit *credit = battle_credit(key, false);
    if (!credit && battle.used == sizeof battle.credits / sizeof *battle.credits) {
        *uncertain = true;
        return 0;
    }
    if (hunt_method(key) != HUNT_SOS) {
        if (credit && credit->field) return 0;
        if (hunt_gender(key) && !battle.first.gender && battle.first.species == hunt_species(key))
            *uncertain = true;
        return field_matches(key, battle.field, battle.ordinary, battle.first);
    }
    const unsigned limit = sizeof battle.helpers / sizeof *battle.helpers;
    const unsigned begin = credit ? credit->helpers : 0;
    if (battle.calls > 32 || battle.uncertain) *uncertain = true;
    u32 count = 0;
    const unsigned oldest = battle.calls > limit ? battle.calls - limit : 0;
    for (unsigned i = begin > oldest ? begin : oldest; i < battle.calls; ++i) {
        const struct BattleOpponent mon = battle.helpers[i % limit];
        if (!mon.counted || mon.species != hunt_species(key) || mon.form != hunt_form(key)) continue;
        if (hunt_gender(key) && !mon.gender) *uncertain = true;
        if (hunt_matches(key, mon.species, mon.form, mon.gender)) ++count;
    }
    return count;
}

static void mark_battle_credit(u32 key)
{
    if (!key || !counter_battle_active()) return;
    struct BattleCredit *credit = battle_credit(key, true);
    if (!credit) return;
    if (hunt_method(key) == HUNT_SOS) credit->helpers = battle.calls;
    else credit->field = true;
}

static u32 battle_auto_target(enum HuntMethod method)
{
    if (method == HUNT_SOS) {
        const unsigned limit = sizeof battle.helpers / sizeof *battle.helpers;
        const unsigned oldest = battle.calls > limit ? battle.calls - limit : 0;
        for (unsigned i = oldest; i < battle.calls; ++i) {
            const struct BattleOpponent mon = battle.helpers[i % limit];
            const u32 key = hunt_key(HUNT_SOS, mon.species, mon.form);
            if (valid_target(key)) return key;
        }
    } else if (method == HUNT_WILD && battle.ordinary) {
        return hunt_key(HUNT_WILD, battle.first.species, battle.first.form);
    } else if ((method == HUNT_BEAST || method == HUNT_LEGEND) &&
               edition_warp_target(battle.first.species) &&
               (method == HUNT_BEAST) == ultra_beast(battle.first.species)) {
        return battle.first.species;
    }
    return 0;
}

bool counter_battle_caught(void)
{
    return counter_battle_active() && atomic_load(&ball_current_caught);
}

static struct BattleChange preview_locked(u32 target, enum HuntMethod method)
{
    struct BattleChange result = {
        .previous = counter_target(), .target = target, .chain = counter_sos_chain(),
        .balls = counter_balls(), .events = battle.calls, .paused = !counting_enabled(),
        .caught = counter_battle_caught()
    };
    if (!target && !counter_auto_target(method)) result.target = battle_auto_target(method);
    if (result.target && result.target != result.previous) {
        result.added = battle_delta(result.target, &result.uncertain);
        result.displaced = displaced_recent_hunt(result.target);
    }
    return result;
}

struct BattleChange counter_preview_battle(u32 target, enum HuntMethod method)
{
    LightLock_Lock(&counter_lock);
    const struct BattleChange result = preview_locked(target, method);
    LightLock_Unlock(&counter_lock);
    return result;
}

bool counter_commit_battle(const struct BattleChange *preview, enum HuntMethod method, bool remove_previous)
{
    const u32 key = preview->target;
    if (key && (!valid_target(key) ||
        (hunt_method(key) == HUNT_LEGEND && !hunt_warp_available(key)))) return false;
    LightLock_Lock(&counter_lock);
    const struct BattleChange current = preview_locked(key, method);
    bool ok = counter_battle_active() && !current.caught && current.previous == preview->previous &&
        current.target == key && current.events == preview->events && current.balls == preview->balls &&
        current.chain == preview->chain && current.paused == preview->paused &&
        current.displaced == preview->displaced && current.added == preview->added;
    if (ok && remove_previous && (!current.previous || current.previous == key ||
                                 counter_pending_shiny())) ok = false;
    // Free the old hunt's slot before inserting the new one. Do not evict
    // another hunt when the user explicitly chose to delete the old one.
    u32 recent_before[RECENT_HUNT_LIMIT];
    if (ok && remove_previous) {
        memcpy(recent_before, recent_keys, sizeof recent_before);
        ok = forget_recent_hunt(current.previous);
    } else if (ok && !key && current.previous) ok = remember_hunt(current.previous);
    if (ok && !select_locked(key, false)) {
        if (remove_previous) save_recent_hunts(recent_before);
        ok = false;
    }
    if (ok) {
        const u32 value = counter_get();
        const u32 added = current.added > UINT32_MAX - value ? UINT32_MAX - value : current.added;
        if (added) set_locked(value + added);
        mark_battle_credit(key);
        const bool wait = !key && !counter_auto_target(method);
        ok = store_auto(wait ? (unsigned)method + 1 : 0) && counter_status() == COUNTER_SAVED;
        atomic_store(&auto_target_error, !ok);
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

void counter_observe(enum HuntMethod method, u32 species, u32 form, enum HuntGender gender)
{
    if (!initialized) return;
    const u32 key = hunt_key(method, species, (method == HUNT_SOS || method == HUNT_GIFT) ? form : 0);
    LightLock_Lock(&counter_lock);
    const bool helper = method == HUNT_SOS && valid_target(key) && counter_battle_active();
    // Arrival is the only event that contributes to the device total.
    // Hunt selection, pauses and retrospective credits affect only the hunt.
    if (helper || (method == HUNT_GIFT && gift_hunt_key(key))) add_stats(1);
    if (helper) {
        const unsigned limit = sizeof battle.helpers / sizeof *battle.helpers;
        if (battle.calls >= limit) battle.uncertain = true;
        battle.helpers[battle.calls % limit] = (struct BattleOpponent){species, form, gender, counting_enabled()};
        if (battle.calls != UINT32_MAX) ++battle.calls;
    }
    if (counter_auto_target(method) && valid_target(key)) {
        const bool selected = select_locked(key, true);
        atomic_store(&auto_target_error, !selected);
        if (selected) store_auto(0);
    }
    if (counting_enabled()) {
        // Count successful calls for the whole fight, regardless of the hunted species.
        if (helper) {
            const u32 chain = atomic_load(&sos_chain);
            if (chain < UINT32_MAX) atomic_store(&sos_chain, chain + 1);
        }
        const u32 value = atomic_load(&counter_value);
        const u32 active = counter_target();
        if (hunt_method(active) == method && hunt_matches(active, species, form, gender) &&
            value != UINT32_MAX) {
            set_locked(value + 1);
            if (helper) mark_battle_credit(active);
        }
    }
    LightLock_Unlock(&counter_lock);
}

// A static selection is tied to its area. Localized map names may
// differ from the labels shown in the static selection list.
static bool counter_static_match(u32 key, u32 zone)
{
    if (hunt_method(key) != HUNT_STATIC) return false;
    const char *place = find_location_name(ultra_sun ? 1 : 2, zone);
    if (!place) return false;
    const char *name = static_hunt_location(key);
    switch (hunt_form(key) - STATIC_FORM_BASE) {
    case 0: return !strcmp(place, "ROUTE 9");
    case 1: case 2: case 3: case 4: return !strcmp(place, "KONIKONI CITY");
    case 5: return !strcmp(place, "ROUTE 2");
    case 7: return !strcmp(place, "SPALTBERG-TUNNEL");
    case 8: return !strcmp(place, "FELSENKUESTE VON PONI");
    case 10: return !strcmp(place, "STRAND VON ULA-ULA");
    default: return !strcmp(place, name);
    }
}

u32 counter_random_key(u32 species, u32 form, u32 zone)
{
    if (warp_target(species)) return species;
    u32 match = 0;
    for (unsigned i = 0; i < STATIC_COUNT; ++i) {
        const u32 key = hunt_list_key(HUNT_STATIC, i);
        if (hunt_species(key) != species || !counter_static_match(key, zone)) continue;
        if (match) return 0;
        match = key;
    }
    return match ? match : hunt_key(HUNT_WILD, species, form);
}

void counter_observe_field(u32 species, u32 form, enum HuntGender gender, u32 zone, u32 opponents)
{
    if (!initialized || !species || species > HUNT_SPECIES_MAX) return;
    LightLock_Lock(&counter_lock);
    if (!counter_battle_active() || !battle.first.species) add_stats(opponents);
    const u32 field = counter_random_key(species, form, zone);
    const bool ordinary = wild_target(species) && hunt_method(field) == HUNT_WILD;
    const struct BattleOpponent first = {species, form, gender, counting_enabled()};
    if (counter_battle_active()) {
        battle.first = first;
        battle.field = field;
        battle.ordinary = ordinary;
    }
    const enum HuntMethod pool = ordinary ? HUNT_WILD : ultra_beast(species) ? HUNT_BEAST : HUNT_LEGEND;
    if (counter_auto_target(pool) && (ordinary || edition_warp_target(species))) {
        const u32 key = ordinary ? hunt_key(HUNT_WILD, species, form < STATIC_FORM_BASE ? form : 0) : species;
        const bool selected = select_locked(key, true);
        atomic_store(&auto_target_error, !selected);
        if (selected) store_auto(0);
    }
    const u32 active = counter_target();
    if (field_matches(active, field, ordinary, first) && counter_get() != UINT32_MAX) {
        set_locked(counter_get() + 1);
        mark_battle_credit(active);
    }
    LightLock_Unlock(&counter_lock);
}

void counter_observe_static(u32 key, enum HuntGender gender)
{
    LightLock_Lock(&counter_lock);
    const u32 active = counter_target();
    if (counter_battle_active()) {
        battle.field = key;
        battle.ordinary = false;
    }
    if (key == (active & HUNT_KEY_MASK) && hunt_matches(active, hunt_species(key), 0, gender) &&
        counting_enabled() && counter_get() != UINT32_MAX) {
        set_locked(counter_get() + 1);
        mark_battle_credit(active);
    }
    LightLock_Unlock(&counter_lock);
}

void counter_set(u32 value)
{
    if (!initialized) return;
    LightLock_Lock(&counter_lock);
    if (counter_target()) {
        set_locked(value);
        if (counter_status() == COUNTER_SAVED) correct_catch_count(false, value);
    }
    LightLock_Unlock(&counter_lock);
}

u32 counter_get(void)
{
    return atomic_load(&counter_value);
}

enum CounterSaveStatus counter_status(void)
{
    return atomic_load(&save_status);
}


u32 counter_target(void)
{
    return atomic_load(&active_key);
}

static bool select_locked(u32 key, bool automatic)
{
    if (key == counter_target()) return true;
    if (!storage_ready) return false;
    if (counter_target() && counter_status() == COUNTER_WRITE_ERROR) set_locked(counter_get());
    if (counter_target() && counter_status() != COUNTER_SAVED) return false;
    if (counter_target() && !catch_flush()) return false;

    char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
    u32 next_generation = 0;
    u32 value = 0;
    struct PendingCatch catch_record = {0};
    struct MultiProgress multi = {0};
    if (key) {
        u32 progress = PROGRESS_LEGACY;
        u32 progress_generation = 0;
        if (!load_record(hunt_path(key, buffer), &next_generation, &value) ||
            !load_record(progress_path(key, buffer), &progress_generation, &progress)) return false;
        if (!multi_progress(key, value, &multi, false)) return false;
        // Versions before 0.5.3 cleared the multi record but left the
        // old progress marker when removing a recent hunt.
        const bool legacy_cleared = value == 0 && !multi.started && !multi.boundary &&
            !multi.config && !multi.anchor && !multi.base;
        if (!catch_read(key, &catch_record)) return false;
        const bool restart = progress == PROGRESS_COMPLETED || progress == PROGRESS_CLEARED ||
            (!catch_record.record && (legacy_cleared ||
             (progress == PROGRESS_LEGACY && (automatic || value) && legacy_completed_hunt(key, value))));
        if (restart) {
            const u32 defaults = atomic_load(&multihunt_config);
            multi = (struct MultiProgress){defaults, 0, 0, unpack_multi(defaults).enabled, true};
            catch_record = (struct PendingCatch){0};
            if (!catch_write(key, catch_record)) return false;
            if (!multi_progress(key, 0, &multi, true)) return false;
            value = 0;
            if (!save_record(hunt_path(key, buffer), &next_generation, value)) return false;
            u32 phases = 0, phase_sequence = 0;
            if (!phase_value(key, &phase_sequence, &phases, false)) return false;
            if (phases) {
                phases = 0;
                if (!phase_value(key, &phase_sequence, &phases, true)) return false;
            }
        }
        if (!multi_progress(key, value, &multi, true)) return false;
        const u32 previous_default = atomic_load(&multihunt_config);
        if (!save_multi_default(multi.config)) return false;
        if (!save_record(progress_path(key, buffer), &progress_generation, PROGRESS_OPEN)) {
            save_multi_default(previous_default);
            return false;
        }
        if (!save_record(path_for(TARGET_PATH, sizeof TARGET_PATH), &selection_generation, key)) {
            if (restart) save_record(progress_path(key, buffer), &progress_generation, progress);
            save_multi_default(previous_default);
            return false;
        }
    } else if (!save_record(path_for(TARGET_PATH, sizeof TARGET_PATH), &selection_generation, 0)) {
        return false;
    }
    u32 phases = 0, phase_sequence = 0;
    if (key) phase_value(key, &phase_sequence, &phases, false);
    atomic_store(&active_phases, phases);
    active_multi = multi;
    generation = next_generation;
    atomic_store(&counter_value, value);
    atomic_store(&active_key, key);
    const u32 thrown = counter_balls();
    catch_apply(key, catch_record);
    if (counter_battle_active()) atomic_store(&balls, thrown);
    atomic_store(&catch_save_error, false);
    remember_hunt(key);
    atomic_store(&save_status, COUNTER_SAVED);
    return true;
}

bool counter_select(u32 key)
{
    if (!initialized || !valid_target(key) ||
        (hunt_method(key) == HUNT_LEGEND && !hunt_warp_available(key))) return false;
    LightLock_Lock(&counter_lock);
    const bool ok = select_locked(key, false);
    if (ok) {
        store_auto(0);
        atomic_store(&auto_target_error, false);
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

bool counter_abort(void)
{
    LightLock_Lock(&counter_lock);
    const u32 key = counter_target();
    u32 previous_recent[RECENT_HUNT_LIMIT];
    memcpy(previous_recent, recent_keys, sizeof previous_recent);
    bool ok = key && storage_ready && catch_flush();
    if (ok && counter_status() != COUNTER_SAVED) set_locked(counter_get());
    if (ok) ok = counter_status() == COUNTER_SAVED && remember_hunt(key);
    if (ok && !select_locked(0, false)) {
        save_recent_hunts(previous_recent);
        ok = false;
    }
    if (ok) {
        store_auto(0);
        atomic_store(&auto_target_error, false);
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

bool counter_edit_recent(u32 key, u32 encounters)
{
    if (!valid_target(key)) return false;
    LightLock_Lock(&counter_lock);
    bool ok = storage_ready;
    if (ok && key == counter_target()) {
        set_locked(encounters);
        ok = counter_status() == COUNTER_SAVED;
    } else if (ok) {
        char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
        u32 sequence = 0;
        u32 previous = 0;
        const FS_Path path = hunt_path(key, buffer);
        ok = load_record(path, &sequence, &previous) && save_record(path, &sequence, encounters);
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

bool counter_remove_recent(u32 key)
{
    if (!valid_target(key)) return false;
    LightLock_Lock(&counter_lock);
    char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
    const bool active = key == counter_target();
    if (active && counter_status() != COUNTER_SAVED) set_locked(counter_get());
    u32 sequence = 0, previous = 0, phase_sequence = 0, old_phases = 0;
    u32 progress_sequence = 0, old_progress = PROGRESS_LEGACY;
    struct PendingCatch old_catch = {0};
    u32 previous_recent[RECENT_HUNT_LIMIT];
    memcpy(previous_recent, recent_keys, sizeof previous_recent);
    struct MultiProgress previous_multi = {0};
    const u32 defaults = atomic_load(&multihunt_config);
    struct MultiProgress cleared = {defaults, 0, 0, unpack_multi(defaults).enabled, true};
    bool ok = storage_ready && (!active || (counter_status() == COUNTER_SAVED && catch_flush())) &&
        load_record(hunt_path(key, buffer), &sequence, &previous) &&
        phase_value(key, &phase_sequence, &old_phases, false) &&
        load_record(progress_path(key, buffer), &progress_sequence, &old_progress) &&
        catch_read(key, &old_catch) && !(old_catch.record & CATCH_SHINY) &&
        multi_progress(key, previous, &previous_multi, false);
    if (ok) {
        u32 zero = 0;
        ok = save_record(hunt_path(key, buffer), &sequence, 0) &&
             (!old_phases || phase_value(key, &phase_sequence, &zero, true)) &&
             multi_progress(key, 0, &cleared, true) &&
             catch_write(key, (struct PendingCatch){0}) &&
             save_record(progress_path(key, buffer), &progress_sequence, PROGRESS_CLEARED) &&
             forget_recent_hunt(key);
        if (ok && active)
            ok = save_record(path_for(TARGET_PATH, sizeof TARGET_PATH), &selection_generation, 0);
        if (!ok) {
            save_record(hunt_path(key, buffer), &sequence, previous);
            if (old_phases) phase_value(key, &phase_sequence, &old_phases, true);
            multi_progress(key, previous, &previous_multi, true);
            catch_write(key, old_catch);
            save_record(progress_path(key, buffer), &progress_sequence, old_progress);
            save_recent_hunts(previous_recent);
            if (active) generation = sequence;
        } else {
            const FS_Path queued = queue_path(key, buffer);
            FSUSER_DeleteFile(archive, queued);
        }
        if (ok && active) {
            active_multi = (struct MultiProgress){0};
            generation = 0;
            atomic_store(&active_key, 0);
            atomic_store(&counter_value, 0);
            atomic_store(&active_phases, 0);
            const u32 thrown = counter_balls();
            catch_apply(0, (struct PendingCatch){0});
            if (counter_battle_active()) atomic_store(&balls, thrown);
            atomic_store(&catch_save_error, false);
            store_auto(0);
            atomic_store(&auto_target_error, false);
            atomic_store(&save_status, COUNTER_SAVED);
        }
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

bool counter_auto_target(enum HuntMethod method)
{
    return atomic_load(&auto_method) == (unsigned)method + 1;
}

bool counter_auto_target_error(void)
{
    return atomic_load(&auto_target_error);
}


bool counter_toggle_auto_target(enum HuntMethod method, u32 expected_target, u32 expected_displaced)
{
    LightLock_Lock(&counter_lock);
    const bool enabled = counter_auto_target(method);
    const u32 active = counter_target();
    bool ok = enabled || (active == expected_target &&
        (!active || (storage_ready && displaced_recent_hunt(active) == expected_displaced)));
    if (ok && !enabled && active) {
        if (counter_status() == COUNTER_WRITE_ERROR) set_locked(counter_get());
        ok = counter_status() == COUNTER_SAVED && remember_hunt(active) && select_locked(0, false);
    }
    if (ok) ok = store_auto(enabled ? 0 : (unsigned)method + 1);
    atomic_store(&auto_target_error, !ok);
    LightLock_Unlock(&counter_lock);
    return ok;
}

bool counting_enabled(void)
{
    return !atomic_load(&counting_paused);
}

bool counter_toggle_counting(void)
{
    LightLock_Lock(&counter_lock);
    const bool paused = counting_enabled();
    const bool ok = storage_ready && save_record(path_for(COUNTING_PATH, sizeof COUNTING_PATH),
                                                 &counting_generation, paused);
    if (ok) atomic_store(&counting_paused, paused);
    LightLock_Unlock(&counter_lock);
    return ok;
}

u32 counter_balls(void) { return atomic_load(&balls); }
u32 counter_sos_chain(void) { return atomic_load(&sos_chain); }
bool counter_can_edit_sos_chain(void)
{
    return atomic_load(&battle_active) && hunt_method(counter_target()) == HUNT_SOS;
}

u32 counter_protected_sos_chain(void)
{
    return counter_can_edit_sos_chain() ? counter_sos_chain() : 0;
}

bool counter_set_sos_chain(u32 value)
{
    LightLock_Lock(&counter_lock);
    const bool active = counter_can_edit_sos_chain();
    if (active) atomic_store(&sos_chain, value);
    LightLock_Unlock(&counter_lock);
    return active;
}

bool counter_set_balls(u32 value)
{
    if (value > BALL_COUNT_MAX) value = BALL_COUNT_MAX;
    LightLock_Lock(&counter_lock);
    const u32 key = counter_target();
    const bool confirmed = key && key == atomic_load(&ball_catch_target) &&
        (atomic_load(&ball_current_target_caught) || !atomic_load(&battle_active));
    bool ok = true;
    if (confirmed) {
        struct PendingCatch changed = pending_catch;
        changed.record = (changed.record & ~BALL_COUNT_MAX) | value;
        ok = catch_write(key, changed);
        if (ok) {
            pending_catch = changed;
            atomic_store(&ball_catch_count, value);
            atomic_store(&catch_save_error, false);
        }
    }
    if (ok) atomic_store(&balls, value);
    LightLock_Unlock(&counter_lock);
    return ok;
}

bool counter_battle_active(void) { return atomic_load(&battle_active); }

void counter_begin_battle(void)
{
    LightLock_Lock(&counter_lock);
    battle.calls = battle.used = battle.field = 0;
    battle.ordinary = battle.uncertain = false;
    battle.first = (struct BattleOpponent){0};
    atomic_store(&sos_chain, 0);
    skipped_ball = false;
    if (pending_catch.record && !counter_pending_shiny()) {
        catch_apply(counter_target(), (struct PendingCatch){0});
        atomic_store(&catch_save_error, !catch_write(counter_target(), pending_catch));
    }
    atomic_store(&ball_current_caught, false);
    atomic_store(&ball_current_target_caught, false);
    atomic_store(&balls, 0);
    atomic_store(&battle_active, true);
    LightLock_Unlock(&counter_lock);
}

void counter_finish_battle(void)
{
    LightLock_Lock(&counter_lock);
    atomic_store(&sos_chain, 0);
    if (atomic_exchange(&battle_active, false) && !atomic_load(&ball_current_caught))
        atomic_store(&balls, counter_archivable_balls());
    catch_flush();
    LightLock_Unlock(&counter_lock);
}

bool counter_ball_thrown(bool caught)
{
    LightLock_Lock(&counter_lock);
    const bool active = atomic_load(&battle_active) && !atomic_load(&ball_current_caught);
    if (active) {
        if (!counting_enabled()) skipped_ball = true;
        if (counting_enabled() && counter_balls() < BALL_COUNT_MAX)
            atomic_store(&balls, counter_balls() + 1);
        if (caught) atomic_store(&ball_current_caught, true);
    }
    LightLock_Unlock(&counter_lock);
    return active;
}

// Only the identified successful catch or the selected gift can set its
// durable archive value. Phase catches retain their own live ball count.
void counter_confirm_caught_target(u32 target, enum HuntGender gender, bool gift, bool shiny, u32 zone)
{
    LightLock_Lock(&counter_lock);
    if (target && target == counter_target() && gender <= GENDERLESS &&
        (gift ? hunt_method(target) == HUNT_GIFT :
                hunt_method(target) != HUNT_GIFT && atomic_load(&ball_current_caught))) {
        if (counter_pending_shiny() && !shiny) {
            LightLock_Unlock(&counter_lock);
            return;
        }
        const u32 value = gift ? 0 : counter_balls();
        const u32 encounters = counter_get();
        struct PendingCatch incoming = {
            .record = CATCH_PRESENT | CATCH_DETAILS | (shiny ? CATCH_SHINY : 0) |
                      (!gift && skipped_ball ? CATCH_PAUSED : 0) | value | ((u32)gender << 14),
            .details = {.time = osGetTime(), .encounters = encounters, .zone = zone,
                .has_multi = active_multi.started,
                .multi = active_multi.started ? multi_total(active_multi, encounters) : 0}
        };
        if (counter_pending_shiny()) {
            u32 pos = 0;
            if (!queue_next(target, &incoming, &pos, true))
                atomic_store(&save_status, COUNTER_WRITE_ERROR);
            LightLock_Unlock(&counter_lock);
            return;
        }
        atomic_store(&ball_catch_count, value);
        atomic_store(&ball_catch_gender, gender);
        atomic_store(&ball_catch_target, target);
        atomic_store(&ball_current_target_caught, !gift);
        pending_catch = incoming;
        atomic_store(&pending_shiny, shiny);
        atomic_store(&catch_save_error, !catch_write(target, pending_catch));
    }
    LightLock_Unlock(&counter_lock);
}

bool counter_resolve_catch(const struct ShinyFind *find, bool paused)
{
    LightLock_Lock(&counter_lock);
    const u32 key = counter_target();
    struct PendingCatch value = {
        .record = CATCH_PRESENT | CATCH_DETAILS | CATCH_SHINY | (paused ? CATCH_PAUSED : 0) |
                  find->balls | ((u32)find->gender << 14),
        .details = {.time = find->time, .zone = find->zone, .encounters = counter_get(),
                    .has_multi = active_multi.started, .multi = multi_total(active_multi, counter_get())}
    };
    u32 pos = 0;
    const bool queued = counter_pending_shiny();
    const bool ok = storage_ready && key && (queued ? queue_next(key, &value, &pos, true) : catch_write(key, value));
    if (ok && !queued) {
        catch_apply(key, value);
        atomic_store(&ball_current_target_caught, true);
        atomic_store(&catch_save_error, false);
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

u32 counter_archivable_balls(void)
{
    const u32 target = counter_target();
    return target && hunt_method(target) != HUNT_GIFT && target == atomic_load(&ball_catch_target)
        ? atomic_load(&ball_catch_count) : 0;
}

u32 counter_recent_hunt(unsigned index, u32 *encounters, u32 *multi, bool *has_multi)
{
    if (index >= RECENT_HUNT_LIMIT) return 0;
    LightLock_Lock(&counter_lock);
    const u32 key = recent_keys[index];
    *encounters = 0;
    if (key == counter_target()) *encounters = counter_get();
    else if (key && storage_ready) {
        char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
        u32 sequence = 0;
        load_record(hunt_path(key, buffer), &sequence, encounters);
    }
    struct MultiProgress progress = {0};
    if (key == counter_target()) progress = active_multi;
    else if (key && storage_ready) multi_progress(key, *encounters, &progress, false);
    *has_multi = key && progress.started;
    *multi = *has_multi ? multi_total(progress, *encounters) : 0;
    LightLock_Unlock(&counter_lock);
    return key;
}

#define ARCHIVE_MAGIC 0x31464e53u
#define ARCHIVE_EXTENDED 0xa0000000u
// A distinct header precedes the wider records. Older 16-byte archives
// stay readable and are converted only when a Multihunt value is saved.
static const struct CounterRecord archive_multi_header = {0x32464e53u, 24, 0, 0x4d554c54u};
struct ArchiveLayout { u32 count; bool multi; bool metadata; bool locations; bool typed; bool masked; };
struct __attribute__((packed, aligned(4))) ArchiveDiskRecord { struct CounterRecord base; u32 multi; u32 multi_check; u32 id[4]; u64 time; u32 edition; char device[24]; u32 metadata_check; u32 zone; u32 zone_check; u32 kind; u32 kind_check; u32 mask_check; };
_Static_assert(offsetof(struct ArchiveDiskRecord, zone) == 80 && offsetof(struct ArchiveDiskRecord, kind) == 88 &&
               offsetof(struct ArchiveDiskRecord, mask_check) == 96 && sizeof(struct ArchiveDiskRecord) == 100 &&
               sizeof(struct ShinyFind) == 96,
               "Archive sizes must match the Windows editor");
static const struct CounterRecord archive_v3_header = {0x33464e53u, 80, 0, 0x4d554c54u};
static const struct CounterRecord archive_v4_header = {0x34464e53u, 88, 0, 0x4d554c54u};
static const struct CounterRecord archive_v5_header = {0x35464e53u, 96, 0, 0x4d554c54u};
static const struct CounterRecord archive_v6_header = {0x36464e53u, 100, 0, 0x4d554c54u};
static bool safe_device(const char *name)
{
    if (!name || strlen(name) >= 24 || *name == ' ') return false;
    for (; *name; ++name)
        if (!((*name >= 'A' && *name <= 'Z') || (*name >= '0' && *name <= '9') ||
              (*name >= 'a' && *name <= 'z') || *name == '-' || *name == '_' ||
              (*name == ' ' && name[1]))) return false;
    return true;
}
void archive_device_get(char name[24])
{
    memset(name, 0, 24);
    Handle file;
    const FS_Path current = path_for(DATA_PATH("Einstellungen/geraet.txt"), sizeof DATA_PATH("Einstellungen/geraet.txt"));
    bool current_exists = false;
    if (file_exists(current, &current_exists) && !current_exists)
        FSUSER_RenameFile(archive, path_for(DATA_PATH("Sicherungen/geraet.bak"), sizeof DATA_PATH("Sicherungen/geraet.bak")), archive, current);
    if (R_SUCCEEDED(FSUSER_OpenFile(&file, archive, current, FS_OPEN_READ, 0))) {
        u32 read = 0;
        FSFILE_Read(file, &read, 0, name, 23);
        FSFILE_Close(file);
        if (!safe_device(name)) name[0] = 0;
    }
}
bool archive_device_set(const char *name)
{
    if (!storage_ready || !safe_device(name)) return false;
    const FS_Path current = path_for(DATA_PATH("Einstellungen/geraet.txt"), sizeof DATA_PATH("Einstellungen/geraet.txt"));
    const FS_Path temp = path_for(DATA_PATH("Einstellungen/geraet.tmp"), sizeof DATA_PATH("Einstellungen/geraet.tmp"));
    const FS_Path backup = path_for(DATA_PATH("Sicherungen/geraet.bak"), sizeof DATA_PATH("Sicherungen/geraet.bak"));
    Handle file;
    bool current_exists = false;
    if (!file_exists(current, &current_exists)) return false;
    if (!current_exists) FSUSER_RenameFile(archive, backup, archive, current);
    FSUSER_DeleteFile(archive, temp);
    if (R_FAILED(FSUSER_OpenFile(&file, archive, temp, FS_OPEN_CREATE | FS_OPEN_WRITE, 0))) return false;
    u32 written = 0;
    bool ok = R_SUCCEEDED(FSFILE_SetSize(file, strlen(name))) &&
        R_SUCCEEDED(FSFILE_Write(file, &written, 0, name, strlen(name), FS_WRITE_FLUSH)) && written == strlen(name);
    ok = R_SUCCEEDED(FSFILE_Close(file)) && ok;
    if (ok) {
        FSUSER_DeleteFile(archive, backup);
        Result moved = FSUSER_RenameFile(archive, current, archive, backup);
        if (R_FAILED(moved) && R_SUMMARY(moved) != RS_NOTFOUND) return false;
        ok = R_SUCCEEDED(FSUSER_RenameFile(archive, temp, archive, current));
        if (!ok && R_SUCCEEDED(moved)) FSUSER_RenameFile(archive, backup, archive, current);
    }
    return ok;
}
bool archive_time_parts(const struct ShinyFind *find, unsigned parts[5])
{
    if (find->time < 2208988800000ULL || find->time > 6311433600000ULL) return false;
    time_t value = (find->time - 2208988800000ULL) / 1000;
    struct tm *date = gmtime(&value);
    if (!date) return false;
    parts[0] = date->tm_mday;
    parts[1] = date->tm_mon + 1;
    parts[2] = date->tm_year + 1900;
    parts[3] = date->tm_hour;
    parts[4] = date->tm_min;
    return true;
}

bool archive_set_time(struct ShinyFind *find, const unsigned parts[5])
{
    if (parts[2] < 2000 || parts[2] > 2100 || !parts[1] || parts[1] > 12 ||
        !parts[0] || parts[0] > 31 || parts[3] > 23 || parts[4] > 59) return false;
    if ((find->unknown & (UNKNOWN_DATE | UNKNOWN_CLOCK)) == (UNKNOWN_DATE | UNKNOWN_CLOCK)) {
        find->time = 0;
        find->unknown &= ~(UNKNOWN_DATE | UNKNOWN_CLOCK);
        return true;
    }
    const unsigned year = find->unknown & UNKNOWN_DATE ? 2000 : parts[2];
    const unsigned month = find->unknown & UNKNOWN_DATE ? 1 : parts[1];
    const unsigned day = find->unknown & UNKNOWN_DATE ? 1 : parts[0];
    const unsigned minutes = find->unknown & UNKNOWN_CLOCK ? 0 : parts[3] * 60 + parts[4];
    // UTC days since 2000, independent of the console time zone.
    unsigned days = 0;
    for (unsigned y = 2000; y < year; ++y) days += y % 4 ? 365 : 366;
    static const unsigned month_days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    for (unsigned m = 1; m < month; ++m)
        days += month_days[m-1] + (m == 2 && !(year % 4));
    days += day - 1;
    find->time = 3155673600000ULL + ((u64)days * 1440 + minutes) * 60000;
    unsigned check[5];
    return archive_time_parts(find, check) && check[0] == day && check[1] == month && check[2] == year;
}

bool archive_date(const struct ShinyFind *find, char out[32])
{
    unsigned parts[5];
    if (!archive_time_parts(find, parts)) {
        strcpy(out, "UNBEKANNT");
        return false;
    }
    if (find->unknown & UNKNOWN_DATE)
        snprintf(out, 32, "%02u:%02u", parts[3], parts[4]);
    else if (find->unknown & UNKNOWN_CLOCK)
        snprintf(out, 32, "%02u.%02u.%04u", parts[0], parts[1], parts[2]);
    else snprintf(out, 32, "%02u.%02u.%04u %02u:%02u", parts[0], parts[1], parts[2], parts[3], parts[4]);
    return true;
}
static bool assign_find_id(struct ShinyFind *find)
{
    if (find->id[0] || find->id[1] || find->id[2] || find->id[3]) return true;
    const FS_Path path = path_for(DATA_PATH("Archiv/fund-id.dat"), sizeof DATA_PATH("Archiv/fund-id.dat"));
    u32 seq = 0, value = 0;
    if (!load_record(path, &seq, &value) || value == UINT32_MAX || !save_record(path, &seq, value + 1)) return false;
    u64 now = osGetTime(), tick = svcGetSystemTick();
    find->id[0] = (u32)now;
    find->id[1] = (u32)(now >> 32) ^ (ultra_sun ? 0x53554e : 0x4d4f4f4e);
    u64 random = 0;
    if (R_SUCCEEDED(psInit())) {
        PS_GenerateRandomBytes(&random, sizeof random);
        psExit();
    }
    if (!random && R_SUCCEEDED(cfguInit())) {
        CFGU_GenHashConsoleUnique(0x53484c50u, &random);
        cfguExit();
    }
    find->id[0] ^= (u32)random;
    find->id[1] ^= (u32)(random >> 32);
    find->id[2] = (u32)tick ^ (u32)(tick >> 32);
    find->id[3] = value + 1;
    return true;
}

static u32 archive_multi_check(u32 value, u32 base_check)
{
    return ((value * 16777619u) ^ base_check ^ 0x4d554c54u) | 1u;
}

static unsigned archive_stride(struct ArchiveLayout layout)
{
    return layout.masked ? 100 : layout.typed ? 96 : layout.locations ? 88 :
           layout.metadata ? 80 : layout.multi ? 24 : sizeof(struct CounterRecord);
}

static u64 archive_offset(struct ArchiveLayout layout, u32 index)
{
    return (layout.multi ? sizeof archive_multi_header : 0) + (u64)index * archive_stride(layout);
}

static bool archive_layout(Handle file, struct ArchiveLayout *layout)
{
    u64 size;
    *layout = (struct ArchiveLayout){0};
    if (R_FAILED(FSFILE_GetSize(file, &size))) return false;
    if (size >= sizeof archive_multi_header) {
        struct CounterRecord header;
        u32 read = 0;
        if (R_FAILED(FSFILE_Read(file, &read, 0, &header, sizeof header)) || read != sizeof header)
            return false;
        if (header.magic == archive_v6_header.magic) {
            if (memcmp(&header, &archive_v6_header, sizeof header)) return false;
            layout->multi = layout->metadata = layout->locations = layout->typed = layout->masked = true;
            size -= sizeof header;
        } else if (header.magic == archive_v5_header.magic) {
            if (memcmp(&header, &archive_v5_header, sizeof header)) return false;
            layout->multi = layout->metadata = layout->locations = layout->typed = true;
            size -= sizeof header;
        } else if (header.magic == archive_v4_header.magic) {
            if (memcmp(&header, &archive_v4_header, sizeof header)) return false;
            layout->multi = layout->metadata = layout->locations = true;
            size -= sizeof header;
        } else if (header.magic == archive_v3_header.magic) {
            if (memcmp(&header, &archive_v3_header, sizeof header)) return false;
            layout->multi = layout->metadata = true;
            size -= sizeof header;
        } else if (header.magic == archive_multi_header.magic) {
            if (memcmp(&header, &archive_multi_header, sizeof header)) return false;
            layout->multi = true;
            size -= sizeof header;
        }
    }
    const u64 count = size / archive_stride(*layout);
    if (count > UINT32_MAX || size % archive_stride(*layout)) return false;
    layout->count = count;
    return true;
}

bool archive_random_valid(const struct ShinyFind *find)
{
    const enum HuntMethod method = hunt_method(find->target);
    return find->random && !find->phase && !find->encounters && !find->multi &&
           !find->has_multi && !hunt_gender(find->target) &&
           (method == HUNT_WILD || method == HUNT_SOS || method == HUNT_STATIC ||
            method == HUNT_LEGEND) && valid_target(find->target);
}

static bool archive_fields_valid(const struct ShinyFind *find)
{
    const u32 mask = find->unknown;
    if (mask > 63 || ((mask & UNKNOWN_ENCOUNTERS) && find->encounters) ||
        ((mask & UNKNOWN_BALLS) && find->balls) ||
        ((mask & UNKNOWN_MULTI) && (!find->has_multi || find->multi)) ||
        ((mask & UNKNOWN_PHASE) && find->phase)) return false;
    if ((mask & (UNKNOWN_DATE | UNKNOWN_CLOCK)) &&
        ((mask & (UNKNOWN_DATE | UNKNOWN_CLOCK)) == (UNKNOWN_DATE | UNKNOWN_CLOCK) ||
         find->time < 2208988800000ULL || find->time > 6311433600000ULL)) return false;
    return !find->random || (!(mask & (UNKNOWN_ENCOUNTERS | UNKNOWN_MULTI | UNKNOWN_PHASE)) &&
                             archive_random_valid(find));
}

static struct CounterRecord archive_record(const struct ShinyFind *find)
{
    u32 magic = ARCHIVE_MAGIC;
    if (find->gender || hunt_gender(find->target) || find->phase)
        magic = ARCHIVE_EXTENDED | ((u32)find->gender << 26) |
            ((u32)hunt_gender(find->target) << 24) | (find->phase & PHASE_MAX);
    struct CounterRecord record = {
        magic, (find->target & HUNT_KEY_MASK) | (find->balls << ARCHIVE_BALL_SHIFT),
        find->encounters, 0
    };
    record.check = checksum(&record);
    return record;
}

static bool archive_read_record(Handle file, struct ArchiveLayout layout, u32 index, struct ShinyFind *find)
{
    struct ArchiveDiskRecord disk = {0};
    u32 bytes = 0;
    const unsigned size = archive_stride(layout);
    if (R_FAILED(FSFILE_Read(file, &bytes, archive_offset(layout, index), &disk, size)) ||
        bytes != size) return false;
    const struct CounterRecord record = disk.base;
    if ((record.magic != ARCHIVE_MAGIC && (record.magic & 0xf0000000u) != ARCHIVE_EXTENDED) ||
        record.check != checksum(&record) ||
        (disk.multi_check && disk.multi_check != archive_multi_check(disk.multi, record.check)) ||
        (!disk.multi_check && disk.multi)) return false;

    const bool extended = record.magic != ARCHIVE_MAGIC;
    const u32 key = hunt_with_gender(record.sequence & HUNT_KEY_MASK,
                                     extended ? (record.magic >> 24) & 3u : 0);
    const u32 phase = extended ? record.magic & PHASE_MAX : 0;
    const bool is_phase = phase || (layout.masked && (disk.kind_check & UNKNOWN_PHASE));
    if (!is_phase && !valid_target(key)) return false;
    if (is_phase && ((hunt_method(key) != HUNT_WILD && hunt_method(key) != HUNT_SOS) ||
                  !hunt_species(key) || hunt_species(key) > HUNT_SPECIES_MAX)) return false;
    *find = (struct ShinyFind){key, record.value, record.sequence >> ARCHIVE_BALL_SHIFT,
                               extended ? (record.magic >> 26) & 3u : 0, phase,
                               disk.multi_check != 0, disk.multi, {0}, 0, 0, {0}, 0, false, 0};
    if (layout.metadata) {
        if (disk.metadata_check != hash_bytes(&disk, offsetof(struct ArchiveDiskRecord, metadata_check)) || disk.edition > 2 ||
            !memchr(disk.device, 0, sizeof disk.device) || !safe_device(disk.device)) return false;
        memcpy(find->id, disk.id, sizeof disk.id);
        find->time = disk.time; find->edition = disk.edition;
        memcpy(find->device, disk.device, sizeof disk.device);
        if (layout.locations) {
            if (disk.zone_check != hash_bytes(&disk, offsetof(struct ArchiveDiskRecord, zone_check)) ||
                (disk.zone && !find_location_name(disk.edition, disk.zone))) return false;
            find->zone = disk.zone;
        }
        if (layout.typed) {
            if (disk.kind > 1 || (layout.masked ? disk.mask_check != hash_bytes(&disk, 96)
                                                : disk.kind_check != hash_bytes(&disk, 92)))
                return false;
            find->random = disk.kind != 0;
            find->unknown = layout.masked ? disk.kind_check : 0;
            if (!archive_fields_valid(find)) return false;
        }
    }
    return true;
}

static bool archive_read_layout(Handle file, struct ArchiveLayout *layout)
{
    if (!archive_layout(file, layout)) return false;
    struct ShinyFind last;
    // Refuse to rewrite a damaged archive, including a damaged last record.
    return !layout->count || archive_read_record(file, *layout, layout->count - 1, &last);
}

static bool archive_write_record(Handle file, struct ArchiveLayout layout, u32 index,
                                 const struct ShinyFind *find, u32 flags)
{
    struct ArchiveDiskRecord record = {0};
    record.base = archive_record(find);
    if (find->has_multi) {
        record.multi = find->multi;
        record.multi_check = archive_multi_check(record.multi, record.base.check);
    }
    if (layout.metadata) {
        struct ShinyFind identified = *find;
        if (!assign_find_id(&identified)) return false;
        memcpy(record.id, identified.id, sizeof record.id);
        record.time = identified.time;
        record.edition = identified.edition;
        memcpy(record.device, identified.device, sizeof record.device);
        record.metadata_check = hash_bytes(&record, offsetof(struct ArchiveDiskRecord, metadata_check));
        record.zone = identified.zone;
        record.zone_check = hash_bytes(&record, offsetof(struct ArchiveDiskRecord, zone_check));
        if (layout.typed) {
            record.kind = identified.random;
            if (layout.masked) {
                record.kind_check = identified.unknown;
                record.mask_check = hash_bytes(&record, 96);
            } else record.kind_check = hash_bytes(&record, 92);
        } else if (identified.random) return false;
    }
    const unsigned size = archive_stride(layout);
    u32 written = 0;
    return R_SUCCEEDED(FSFILE_Write(file, &written, archive_offset(layout, index), &record, size, flags)) &&
        written == size;
}

// 0.4.5 stored no completion marker. Use its archive and the recent list.
static bool legacy_completed_hunt(u32 key, u32 encounters)
{
    for (unsigned i = 0; i < RECENT_HUNT_LIMIT; ++i)
        if (recent_keys[i] == key) return false;
    Handle file;
    if (R_FAILED(FSUSER_OpenFile(&file, archive, path_for(ARCHIVE_PATH, sizeof ARCHIVE_PATH),
                                 FS_OPEN_READ, 0))) return false;
    bool complete = false;
    struct ArchiveLayout layout;
    if (archive_read_layout(file, &layout)) {
        for (u32 i = layout.count; i > 0; --i) {
            struct ShinyFind find;
            if (!archive_read_record(file, layout, i - 1, &find)) break;
            if (!archive_phase(&find) && !find.random && !(find.unknown & UNKNOWN_ENCOUNTERS) && find.target == key) {
                complete = find.encounters == encounters;
                break;
            }
        }
    }
    FSFILE_Close(file);
    return complete;
}

bool archive_find_count(u32 *count)
{
    if (!storage_ready) return false;

    Handle file;
    const FS_Path path = path_for(ARCHIVE_PATH, sizeof ARCHIVE_PATH);
    const Result result = FSUSER_OpenFile(&file, archive, path, FS_OPEN_READ, 0);
    if (R_FAILED(result)) {
        *count = 0;
        return R_SUMMARY(result) == RS_NOTFOUND;
    }
    struct ArchiveLayout layout;
    const bool ok = archive_read_layout(file, &layout);
    *count = ok ? layout.count : 0;
    FSFILE_Close(file);
    return ok;
}

bool archive_read_find(u32 index, struct ShinyFind *find)
{
    if (!storage_ready) return false;

    Handle file;
    const FS_Path path = path_for(ARCHIVE_PATH, sizeof ARCHIVE_PATH);
    if (R_FAILED(FSUSER_OpenFile(&file, archive, path, FS_OPEN_READ, 0))) return false;
    struct ArchiveLayout layout;
    const bool ok = archive_read_layout(file, &layout) && index < layout.count &&
        archive_read_record(file, layout, index, find);
    FSFILE_Close(file);
    return ok;
}


bool archive_foreign(const struct ShinyFind *find)
{
    return find->edition && find->edition != (ultra_sun ? 1u : 2u);
}

// Only the browsing view can open the other edition. It never runs migration,
// recovery or metadata conversion on that file. Keep local indices unchanged.
static Result open_other_archive(Handle *file)
{
    const char *paths[] = {
        ultra_sun ? MOON_DIRECTORY "Shinyhelfer/Archiv/archiv.dat" : SUN_DIRECTORY "Shinyhelfer/Archiv/archiv.dat",
        ultra_sun ? MOON_DIRECTORY "Shinyhelfer/archiv.dat" : SUN_DIRECTORY "Shinyhelfer/archiv.dat",
        ultra_sun ? MOON_DIRECTORY "archiv.dat" : SUN_DIRECTORY "archiv.dat"
    };
    Result result;
    for (unsigned i = 0; i < sizeof paths / sizeof *paths; ++i) {
        result = FSUSER_OpenFile(file, archive, fsMakePath(PATH_ASCII, paths[i]), FS_OPEN_READ, 0);
        if (R_SUCCEEDED(result) || R_SUMMARY(result) != RS_NOTFOUND) break;
    }
    return result;
}

// Cache the common case without making the size of the archive a RAM limit.
static u32 local_ids[256][4], other_ids[256][4];

static bool seen_find(Handle file, struct ArchiveLayout layout, u32 count,
                      u32 ids[][4], const struct ShinyFind *find, bool *duplicate)
{
    *duplicate = false;
    if (!layout.metadata || !(find->id[0] | find->id[1] | find->id[2] | find->id[3])) return true;
    for (u32 i = 0; i < count; ++i) {
        struct ShinyFind old;
        const u32 *id;
        if (i < sizeof local_ids / sizeof *local_ids) id = ids[i];
        else {
            if (!archive_read_record(file, layout, i, &old)) return false;
            id = old.id;
        }
        if (!memcmp(id, find->id, sizeof find->id)) {
            *duplicate = true;
            break;
        }
    }
    return true;
}

bool archive_visit_finds(void (*visit)(u32, const struct ShinyFind *, bool, void *),
                         void *data, bool both, bool *other_error)
{
    *other_error = false;
    if (!storage_ready) return false;
    Handle local = 0, other = 0;
    struct ArchiveLayout own = {0}, foreign = {0};
    const Result opened = FSUSER_OpenFile(&local, archive, path_for(ARCHIVE_PATH, sizeof ARCHIVE_PATH),
                                         FS_OPEN_READ, 0);
    const bool present = R_SUCCEEDED(opened);
    bool ok = present ? archive_read_layout(local, &own) : R_SUMMARY(opened) == RS_NOTFOUND;
    for (u32 i = 0; ok && i < own.count; ++i) {
        struct ShinyFind find;
        bool duplicate;
        ok = archive_read_record(local, own, i, &find) &&
             seen_find(local, own, i, local_ids, &find, &duplicate);
        if (!ok) break;
        if (i < sizeof local_ids / sizeof *local_ids) memcpy(local_ids[i], find.id, sizeof find.id);
        if (!duplicate && (both || !archive_foreign(&find))) visit(i, &find, false, data);
    }
    if (ok && both) {
        const Result result = open_other_archive(&other);
        if (R_SUCCEEDED(result)) {
            bool readable = archive_read_layout(other, &foreign) && foreign.count <= UINT32_MAX - own.count;
            for (u32 i = 0; readable && i < foreign.count; ++i) {
                struct ShinyFind find;
                bool duplicate;
                readable = archive_read_record(other, foreign, i, &find) &&
                           seen_find(local, own, own.count, local_ids, &find, &duplicate);
                if (!readable) break;
                if (!duplicate) readable = seen_find(other, foreign, i, other_ids, &find, &duplicate);
                if (i < sizeof other_ids / sizeof *other_ids) memcpy(other_ids[i], find.id, sizeof find.id);
                if (readable && !duplicate) visit(own.count + i, &find, true, data);
            }
            const Result closed = FSFILE_Close(other);
            *other_error = !readable || R_FAILED(closed);
        } else *other_error = R_SUMMARY(result) != RS_NOTFOUND;
    }
    if (present && R_FAILED(FSFILE_Close(local))) ok = false;
    return ok;
}

static bool export_line(Handle file, u64 *offset, const char *line)
{
    u32 length = 0, written = 0;
    while (line[length]) ++length;
    if (R_FAILED(FSFILE_Write(file, &written, *offset, line, length, 0)) ||
        written != length) return false;
    *offset += written;
    return true;
}

static char *export_field(char *out, const char *field)
{
    while (*field) *out++ = *field++;
    return out;
}

static char *export_number(char *out, u32 value)
{
    char digits[10];
    unsigned count = 0;
    do {
        digits[count++] = '0' + value % 10;
        value /= 10;
    } while (value);
    while (count) *out++ = digits[--count];
    return out;
}

static bool export_entry(Handle file, u64 *offset, u32 key, u32 encounters, const struct ShinyFind *find, unsigned version)
{
    char name[32], line[512];
    char *end = export_field(line, hunt_target_category(key));
    end = export_field(end, ": ");
    end = export_field(end, hunt_name(key, name));
    if (find && find->random) end = export_field(end, " | Zufallsfund");
    else {
        end = export_field(end, " | Begegnungen: ");
        end = find && (find->unknown & UNKNOWN_ENCOUNTERS) ? export_field(end, "Unbekannt") : export_number(end, encounters);
    }
    if (find && find->has_multi) {
        end = export_field(end, " | Multi-Begegnungen: ");
        end = find->unknown & UNKNOWN_MULTI ? export_field(end, "Unbekannt") : export_number(end, find->multi);
    }
    if (!find) {
        struct MultiProgress progress = active_multi;
        if (key != counter_target() && !multi_progress(key, encounters, &progress, false)) return false;
        if (progress.started) {
            end = export_field(end, " | Multi-Begegnungen: ");
            end = export_number(end, multi_total(progress, encounters));
        }
    }
    if (find) {
        end = export_field(end, " | Geworfene Baelle: ");
        end = find->unknown & UNKNOWN_BALLS ? export_field(end, "Unbekannt") : export_number(end, find->balls);
        end = export_field(end, " | Geschlecht: ");
        end = export_field(end, hunt_gender_name(find->gender));
        if (archive_phase(find)) {
            end = export_field(end, " | Phasen-Shiny: Phase ");
            end = find->unknown & UNKNOWN_PHASE ? export_field(end, "Unbekannt") : export_number(end, find->phase);
        }
        char date[32]; archive_date(find, date);
        end = export_field(end, find->unknown & UNKNOWN_DATE ? " | Uhrzeit: " : " | Datum: ");
        end = export_field(end, date);
        const char *place = find_location_name(find->edition, find->zone);
        if (place) {
            end = export_field(end, " | Fundort: ");
            end = export_field(end, place);
        }
        end = export_field(end, " | Herkunft: ");
        end = export_field(end, find->edition == 1 ? "US" : find->edition == 2 ? "UM" : "Unbekannt");
        end = export_field(end, " / ");
        end = export_field(end, find->device[0] ? find->device : "Unbekannt");
    }
    end = export_field(end, "\r\n");
    *end = 0;
    if (!export_line(file, offset, line)) return false;
    if (!find) return true;
    snprintf(line, sizeof line, "FUND|%08lx%08lx%08lx%08lx|%lu|%lu|%lu|%u|%lu|%u|%lu|%llu|%lu|%s|%lu",
        (unsigned long)find->id[0], (unsigned long)find->id[1], (unsigned long)find->id[2], (unsigned long)find->id[3],
        (unsigned long)find->target, (unsigned long)find->encounters, (unsigned long)find->balls,
        (unsigned)find->gender, (unsigned long)find->phase, (unsigned)find->has_multi, (unsigned long)find->multi,
        (unsigned long long)find->time, (unsigned long)find->edition, find->device[0] ? find->device : "-", (unsigned long)find->zone);
    if (version >= 5) strcat(line, find->random ? "|1" : "|0");
    if (version >= 6) {
        char *tail = line + strlen(line);
        *tail++ = '|';
        *export_number(tail, find->unknown) = 0;
    }
    strcat(line, "\r\n");
    return export_line(file, offset, line);
}

static bool write_hunt_report(Handle output)
{
    u64 offset = 0;
    Handle source;
    const Result opened = FSUSER_OpenFile(&source, archive, path_for(ARCHIVE_PATH, sizeof ARCHIVE_PATH),
                                          FS_OPEN_READ, 0);
    if (R_FAILED(opened)) return false;
    struct ArchiveLayout layout;
    bool ok = archive_read_layout(source, &layout);
    const unsigned version = layout.masked ? 6 : layout.typed ? 5 : 4;
    if (ok) ok = export_line(output, &offset, layout.masked ? "SHINYHELFER-ARCHIV-6\r\n" :
                             layout.typed ? "SHINYHELFER-ARCHIV-5\r\n" : "SHINYHELFER-ARCHIV-4\r\n");
    if (ok) ok = export_line(output, &offset, ultra_sun ? "Ultra Sonne - Shinyhelfer\r\n\r\nArchiv\r\n"
                                                         : "Ultra Mond - Shinyhelfer\r\n\r\nArchiv\r\n");
    const u32 count = ok ? layout.count : 0;
    for (u32 i = 0; ok && i < count; ++i) {
        struct ShinyFind find;
        ok = archive_read_record(source, layout, i, &find) &&
             export_entry(output, &offset, find.target, find.encounters, &find, version);
    }
    if (R_FAILED(FSFILE_Close(source))) ok = false;
    if (!ok || (!count && !export_line(output, &offset, "Keine Funde\r\n")) || !export_line(output, &offset, "ENDE-FUNDE\r\n")) return false;

    const u32 active = counter_target();
    if (!export_line(output, &offset, "\r\nAktuelle Hunt\r\n") ||
        !(active ? export_entry(output, &offset, active, counter_get(), NULL, false) :
                   export_line(output, &offset, "Keine laufende Hunt\r\n")) ||
        !export_line(output, &offset, "\r\nKurzliste laufender Jagden\r\n")) return false;

    if (!recent_keys[0]) return export_line(output, &offset, "Keine Eintraege\r\n");
    for (unsigned i = 0; i < RECENT_HUNT_LIMIT && recent_keys[i]; ++i) {
        const u32 key = recent_keys[i];
        u32 value = counter_get();
        if (key != active) {
            char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
            u32 sequence = 0;
            value = 0;
            if (!load_record(hunt_path(key, buffer), &sequence, &value)) return false;
        }
        if (!export_entry(output, &offset, key, value, NULL, false)) return false;
    }
    return true;
}

static bool archive_rewrite(u32 index, bool remove, const struct ShinyFind *edit,
                            const struct ShinyFind *append);
static bool ensure_metadata(void)
{
    Handle file;
    const FS_Path current = path_for(ARCHIVE_PATH, sizeof ARCHIVE_PATH);
    if (R_FAILED(FSUSER_OpenFile(&file, archive, current, FS_OPEN_READ | FS_OPEN_CREATE | FS_OPEN_WRITE, 0))) return false;
    struct ArchiveLayout layout;
    bool ok = archive_read_layout(file, &layout);
    FSFILE_Close(file);
    return ok && (layout.locations || archive_rewrite(UINT32_MAX, false, NULL, NULL));
}
static void named_path(char *out, const char *folder, const char *name)
{
    snprintf(out, 160, "%s%s/%s", ultra_sun ? SUN_DIRECTORY "Shinyhelfer" : MOON_DIRECTORY "Shinyhelfer", folder, name);
}
bool export_hunt_report(const char *name, char filename[EXPORT_FILENAME_SIZE])
{
    filename[0] = 0;
    if (!storage_ready || !safe_device(name) || !*name) return false;
    LightLock_Lock(&counter_lock);
    char path[160];
    Handle output;
    bool ok = recover_archive() && ensure_metadata();
    if (ok) {
        ok = false;
        for (unsigned i = 1; i < 10000; ++i) {
            if (i == 1) snprintf(filename, EXPORT_FILENAME_SIZE, "%s.txt", name);
            else snprintf(filename, EXPORT_FILENAME_SIZE, "%s-%u.txt", name, i);
            named_path(path, "/Export", filename);
            Result exists = FSUSER_OpenFile(&output, archive, fsMakePath(PATH_ASCII, path), FS_OPEN_READ, 0);
            if (R_SUCCEEDED(exists)) { FSFILE_Close(output); continue; }
            if (R_SUMMARY(exists) != RS_NOTFOUND) break;
            ok = R_SUCCEEDED(FSUSER_OpenFile(&output, archive, fsMakePath(PATH_ASCII, path), FS_OPEN_WRITE | FS_OPEN_CREATE, 0));
            if (ok) {
                ok = write_hunt_report(output) && R_SUCCEEDED(FSFILE_Flush(output));
                ok = R_SUCCEEDED(FSFILE_Close(output)) && ok;
                if (!ok) FSUSER_DeleteFile(archive, fsMakePath(PATH_ASCII, path));
            }
            break;
        }
    }
    if (!ok) filename[0] = 0;
    LightLock_Unlock(&counter_lock);
    return ok;
}

// One durable intent per edition. A committed archive record is identified
// by its ID, so a retry never appends the same capture twice.
#define ACTION_PATH DATA_PATH("Archiv/abschluss.dat")
#define EXTRA_PATH DATA_PATH("Archiv/offen.dat")
enum ActionKind { ACTION_ARCHIVE = 1, ACTION_REACTIVATE, ACTION_EXTRA };
struct HuntAction {
    struct ShinyFind find;
    struct PendingCatch next;
    u32 kind, position, flags, sequence, check;
};

static bool read_action(FS_Path path, struct HuntAction *action)
{
    *action = (struct HuntAction){0};
    Handle file;
    const Result open = FSUSER_OpenFile(&file, archive, path, FS_OPEN_READ, 0);
    if (R_FAILED(open)) return R_SUMMARY(open) == RS_NOTFOUND;
    struct HuntAction slots[2] = {0};
    u32 bytes = 0;
    const Result result = FSFILE_Read(file, &bytes, 0, slots, sizeof slots);
    if (R_FAILED(FSFILE_Close(file)) || R_FAILED(result)) return false;
    for (unsigned i = 0; i < bytes / sizeof slots[0]; ++i) {
        const struct HuntAction *entry = &slots[i];
        if (entry->kind < ACTION_ARCHIVE || entry->kind > ACTION_EXTRA ||
            entry->check != hash_bytes(entry, offsetof(struct HuntAction, check))) continue;
        if (!action->kind || (s32)(entry->sequence - action->sequence) > 0) *action = *entry;
    }
    return !bytes || action->kind;
}

static bool write_action(FS_Path path, struct HuntAction action)
{
    struct HuntAction old;
    if (!read_action(path, &old)) return false;
    action.sequence = old.sequence + 1;
    action.check = hash_bytes(&action, offsetof(struct HuntAction, check));
    Handle file;
    if (R_FAILED(FSUSER_OpenFile(&file, archive, path, FS_OPEN_WRITE | FS_OPEN_CREATE, 0))) return false;
    u32 bytes = 0;
    const Result result = FSFILE_Write(file, &bytes, (action.sequence & 1u) ? 0 : sizeof action,
                                      &action, sizeof action, FS_WRITE_FLUSH);
    return R_SUCCEEDED(FSFILE_Close(file)) && R_SUCCEEDED(result) && bytes == sizeof action;
}

static bool archive_id_index(const struct ShinyFind *find, u32 *index)
{
    u32 count = 0;
    if (!archive_find_count(&count)) return false;
    *index = UINT32_MAX;
    for (u32 i = count; i; --i) {
        struct ShinyFind old;
        if (!archive_read_find(i - 1, &old)) return false;
        if (!memcmp(find->id, old.id, sizeof old.id)) {
            *index = i - 1;
            break;
        }
    }
    return true;
}

bool pending_extra_store(struct ShinyFind *find, u32 flags)
{
    if (!storage_ready) return false;
    LightLock_Lock(&counter_lock);
    struct HuntAction saved = {.find = *find, .kind = ACTION_EXTRA, .flags = flags};
    const bool ok = assign_find_id(&saved.find) &&
        write_action(path_for(EXTRA_PATH, sizeof EXTRA_PATH), saved);
    if (ok) *find = saved.find;
    LightLock_Unlock(&counter_lock);
    return ok;
}

bool pending_extra_clear(void)
{
    const Result result = FSUSER_DeleteFile(archive, path_for(EXTRA_PATH, sizeof EXTRA_PATH));
    return R_SUCCEEDED(result) || R_SUMMARY(result) == RS_NOTFOUND;
}

bool pending_extra_get(struct ShinyFind *find, u32 *flags)
{
    struct HuntAction saved;
    if (!storage_ready || !read_action(path_for(EXTRA_PATH, sizeof EXTRA_PATH), &saved) ||
        saved.kind != ACTION_EXTRA) return false;
    u32 index;
    if (archive_id_index(&saved.find, &index) && index != UINT32_MAX) {
        pending_extra_clear();
        return false;
    }
    *find = saved.find;
    *flags = saved.flags;
    return true;
}

static bool archive_append(const struct ShinyFind *original, u32 *index)
{
    struct ShinyFind metadata = *original;
    if (!metadata.time) metadata.time = osGetTime();
    metadata.edition = ultra_sun ? 1 : 2;
    archive_device_get(metadata.device);
    if (!recover_archive() || !ensure_metadata()) return false;
    if (metadata.id[0] || metadata.id[1] || metadata.id[2] || metadata.id[3]) {
        u32 existing;
        if (!archive_id_index(&metadata, &existing)) return false;
        if (existing != UINT32_MAX) {
            if (index) *index = existing;
            return true;
        }
    }
    if (index && !archive_find_count(index)) return false;
    return archive_rewrite(UINT32_MAX, false, NULL, &metadata);
}

static bool restart_copy(FS_Path source, FS_Path destination)
{
    Handle input, copy;
    if (R_FAILED(FSUSER_OpenFile(&input, archive, source, FS_OPEN_READ, 0))) return false;
    u64 size = 0;
    bool ok = R_SUCCEEDED(FSFILE_GetSize(input, &size)) &&
              R_SUCCEEDED(FSUSER_OpenFile(&copy, archive, destination, FS_OPEN_WRITE | FS_OPEN_CREATE, 0));
    u8 original[512], saved[512];
    if (ok) {
        for (u64 offset = 0; ok && offset < size; offset += sizeof original) {
            const u32 length = size - offset < sizeof original ? size - offset : sizeof original;
            u32 read = 0, written = 0;
            ok = R_SUCCEEDED(FSFILE_Read(input, &read, offset, original, length)) && read == length &&
                 R_SUCCEEDED(FSFILE_Write(copy, &written, offset, original, length, 0)) && written == length;
        }
        if (ok) ok = R_SUCCEEDED(FSFILE_Flush(copy));
        if (R_FAILED(FSFILE_Close(copy))) ok = false;
    }
    // Reopen the flushed file and verify its entire contents against the source.
    if (ok && R_SUCCEEDED(FSUSER_OpenFile(&copy, archive, destination, FS_OPEN_READ, 0))) {
        u64 copied_size = 0;
        ok = R_SUCCEEDED(FSFILE_GetSize(copy, &copied_size)) && copied_size == size;
        for (u64 offset = 0; ok && offset < size; offset += sizeof original) {
            const u32 length = size - offset < sizeof original ? size - offset : sizeof original;
            u32 read = 0, verified = 0;
            ok = R_SUCCEEDED(FSFILE_Read(input, &read, offset, original, length)) && read == length &&
                 R_SUCCEEDED(FSFILE_Read(copy, &verified, offset, saved, length)) && verified == length &&
                 !memcmp(original, saved, length);
        }
        if (R_FAILED(FSFILE_Close(copy))) ok = false;
    } else ok = false;
    if (R_FAILED(FSFILE_Close(input))) ok = false;
    return ok;
}

static bool restart_folder(const char *root, const char *name)
{
    char source[80], target[128];
    snprintf(source, sizeof source, "%s/%s", DATA_DIRECTORY, name);
    snprintf(target, sizeof target, "%s/%s", root, name);
    if (R_FAILED(FSUSER_CreateDirectory(archive, fsMakePath(PATH_ASCII, target), 0))) return false;
    strcat(target, "/");
    Handle dir;
    if (R_FAILED(FSUSER_OpenDirectory(&dir, archive, fsMakePath(PATH_ASCII, source)))) return false;
    strcat(source, "/");
    FS_DirectoryEntry entry;
    bool ok = true;
    while (ok) {
        u32 count = 0;
        ok = R_SUCCEEDED(FSDIR_Read(dir, &count, 1, &entry));
        if (!ok || !count) break;
        if (entry.attributes & FS_ATTRIBUTE_DIRECTORY) continue;
        unsigned length = 0;
        while (length < sizeof entry.name / sizeof *entry.name && entry.name[length]) ++length;
        if (!length || length == sizeof entry.name / sizeof *entry.name) {
            ok = false;
            break;
        }
        u16 from[512], to[512];
        const FS_Path input = migration_path(from, source, entry.name, length);
        const FS_Path output = migration_path(to, target, entry.name, length);
        ok = restart_copy(input, output);
    }
    return R_SUCCEEDED(FSDIR_Close(dir)) && ok;
}

bool counter_backup_for_restart(void)
{
    LightLock_Lock(&counter_lock);
    bool ok = storage_ready && counter_status() == COUNTER_SAVED &&
              !counter_auto_target_error() && stats_saved && catch_flush();
    char final[96], temporary[104];
    snprintf(final, sizeof final, "%s/Neustart-%llu", DATA_PATH("Sicherungen"),
             (unsigned long long)osGetTime());
    snprintf(temporary, sizeof temporary, "%s.tmp", final);
    const FS_Path pending = fsMakePath(PATH_ASCII, temporary);
    const FS_Path complete = fsMakePath(PATH_ASCII, final);
    if (ok) ok = R_SUCCEEDED(FSUSER_CreateDirectory(archive, pending, 0));
    if (ok) {
        ok = restart_folder(temporary, "Archiv") && restart_folder(temporary, "Jagden") &&
             restart_folder(temporary, "Einstellungen") &&
             R_SUCCEEDED(FSUSER_RenameDirectory(archive, pending, archive, complete));
        // A failed copy stays marked as incomplete, separate from previous backups.
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

static bool backup_archive(bool importing)
{
    const FS_Path current = path_for(ARCHIVE_PATH, sizeof ARCHIVE_PATH);
    const FS_Path saved = importing ? path_for(DATA_PATH("Sicherungen/archiv-import.bak"), sizeof DATA_PATH("Sicherungen/archiv-import.bak")) : path_for(DATA_PATH("Sicherungen/archiv-auto.bak"), sizeof DATA_PATH("Sicherungen/archiv-auto.bak"));
    const FS_Path temp = path_for(DATA_PATH("Sicherungen/archiv-auto.tmp"), sizeof DATA_PATH("Sicherungen/archiv-auto.tmp"));
    const FS_Path old = importing ? path_for(DATA_PATH("Sicherungen/archiv-import-alt.bak"), sizeof DATA_PATH("Sicherungen/archiv-import-alt.bak")) : path_for(DATA_PATH("Sicherungen/archiv-auto-alt.bak"), sizeof DATA_PATH("Sicherungen/archiv-auto-alt.bak"));
    Handle in, out;
    bool saved_exists = false;
    if (!file_exists(saved, &saved_exists)) return false;
    if (!saved_exists) FSUSER_RenameFile(archive, old, archive, saved);
    if (R_FAILED(FSUSER_OpenFile(&in, archive, current, FS_OPEN_READ, 0))) return false;
    FSUSER_DeleteFile(archive, temp);
    bool ok = R_SUCCEEDED(FSUSER_OpenFile(&out, archive, temp, FS_OPEN_WRITE | FS_OPEN_CREATE, 0));
    if (ok) {
        u8 buf[512]; u64 off = 0; u32 got = 0, written = 0;
        do {
            ok = R_SUCCEEDED(FSFILE_Read(in, &got, off, buf, sizeof buf));
            if (ok && got) ok = R_SUCCEEDED(FSFILE_Write(out, &written, off, buf, got, 0)) && written == got;
            off += got;
        } while (ok && got);
        ok = R_SUCCEEDED(FSFILE_Flush(out)) && ok;
        ok = R_SUCCEEDED(FSFILE_Close(out)) && ok;
    }
    FSFILE_Close(in);
    if (!ok) return false;
    FSUSER_DeleteFile(archive, old);
    Result moved = FSUSER_RenameFile(archive, saved, archive, old);
    if (R_FAILED(moved) && R_SUMMARY(moved) != RS_NOTFOUND) return false;
    ok = R_SUCCEEDED(FSUSER_RenameFile(archive, temp, archive, saved));
    if (!ok && R_SUCCEEDED(moved)) FSUSER_RenameFile(archive, old, archive, saved);
    return ok;
}

static atomic_bool archive_backup_error;
bool archive_backup_failed(void) { return atomic_load(&archive_backup_error); }

bool archive_record_extra(const struct ShinyFind *find, u32 *index)
{
    if (!storage_ready || !find || (find->random ? !archive_random_valid(find) :
        (!find->phase || find->phase > PHASE_MAX))) return false;
    LightLock_Lock(&counter_lock);
    const bool ok = archive_append(find, index);
    if (ok) {
        atomic_store(&archive_backup_error, !backup_archive(false));
        pending_extra_clear();
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

static bool finish_archive(const struct HuntAction *action)
{
    const u32 key = action->find.target;
    char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
    u32 sequence = 0, previous = 0;
    if (action->position) {
        const FS_Path queue = queue_path(key, buffer);
        if (!load_record(queue, &sequence, &previous) ||
            !catch_write(key, action->next) ||
            (previous != action->position && !save_record(queue, &sequence, action->position)))
            return false;
        if (counter_target() == key) catch_apply(key, action->next);
        return true;
    }
    const FS_Path progress = progress_path(key, buffer);
    if (!load_record(progress, &sequence, &previous) ||
        (previous != PROGRESS_COMPLETED && !save_record(progress, &sequence, PROGRESS_COMPLETED)) ||
        !forget_recent_hunt(key) || !catch_write(key, (struct PendingCatch){0})) return false;
    if (counter_target() == key) {
        atomic_store(&catch_save_error, false);
        if (!select_locked(0, false)) return false;
        store_auto(0);
    }
    return true;
}

static bool finish_reactivation(const struct ShinyFind *find)
{
    char buffer[sizeof COUNTER_DIRECTORY "sos000-00-m.dat"];
    const u32 key = find->target;
    const bool active = key == counter_target();
    u32 seq = 0, value = 0;
    const FS_Path path = hunt_path(key, buffer);
    if (!load_record(path, &seq, &value)) return false;
    struct MultiProgress progress = active_multi;
    if (!active && !multi_progress(key, value, &progress, false)) return false;
    const u32 old_multi = multi_total(progress, active ? counter_get() : value);
    const u32 old_value = value;
    if (active && counter_get() > value) value = counter_get();
    if (find->encounters > value) value = find->encounters;
    if (find->has_multi || progress.started) {
        const u32 best = find->has_multi && find->multi > old_multi ? find->multi : old_multi;
        if (!progress.started || value != old_value || best != old_multi) {
            progress.started = true;
            progress.anchor = value;
            progress.base = best;
            progress.boundary = false;
            if (!multi_progress(key, value, &progress, true)) return false;
        }
    }
    if (value != old_value && !save_record(path, &seq, value)) return false;
    if (active) {
        generation = seq;
        active_multi = progress;
        atomic_store(&counter_value, value);
        atomic_store(&save_status, COUNTER_SAVED);
    }
    const FS_Path marker = progress_path(key, buffer);
    u32 marker_seq = 0, state = 0;
    return load_record(marker, &marker_seq, &state) &&
           (state == PROGRESS_OPEN || save_record(marker, &marker_seq, PROGRESS_OPEN)) &&
           remember_hunt(key);
}

static bool recover_hunt_action(void)
{
    const FS_Path path = path_for(ACTION_PATH, sizeof ACTION_PATH);
    struct HuntAction action;
    if (!read_action(path, &action)) return false;
    if (!action.kind) return true;
    u32 index;
    if (!archive_id_index(&action.find, &index)) return false;
    if (action.kind == ACTION_ARCHIVE && index != UINT32_MAX && !finish_archive(&action)) return false;
    if (action.kind == ACTION_REACTIVATE && index == UINT32_MAX && !finish_reactivation(&action.find)) return false;
    return R_SUCCEEDED(FSUSER_DeleteFile(archive, path));
}

bool archive_record_find(enum HuntGender gender, u32 *index)
{
    if (!storage_ready || counter_battle_active()) return false;
    LightLock_Lock(&counter_lock);
    const u32 key = counter_target();
    const bool multi = active_multi.started;
    if (key && key == atomic_load(&ball_catch_target))
        gender = atomic_load(&ball_catch_gender);
    struct HuntAction action = {.kind = ACTION_ARCHIVE, .find = {
        .target = key, .encounters = counter_get(), .balls = counter_archivable_balls(),
        .gender = gender, .has_multi = multi, .multi = multi ? multi_total(active_multi, counter_get()) : 0}};
    pending_find_locked(&action.find);
    bool ok = key && catch_flush() && queue_next(key, &action.next, &action.position, false) &&
        assign_find_id(&action.find) && write_action(path_for(ACTION_PATH, sizeof ACTION_PATH), action);
    if (ok) {
        ok = archive_append(&action.find, index);
        if (ok) atomic_store(&archive_backup_error, !backup_archive(false));
        if (!recover_hunt_action() && !recover_hunt_action()) {
            storage_ready = false;
            atomic_store(&save_status, COUNTER_WRITE_ERROR);
        }
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

static Handle import_staging;
static unsigned import_pending;
static bool import_stage_read(unsigned index, struct ShinyFind *find)
{
    u32 got = 0;
    return R_SUCCEEDED(FSFILE_Read(import_staging, &got, (u64)index * sizeof *find, find, sizeof *find)) && got == sizeof *find;
}
static bool import_stage_write(unsigned index, const struct ShinyFind *find)
{
    u32 written = 0;
    return R_SUCCEEDED(FSFILE_Write(import_staging, &written, (u64)index * sizeof *find, find, sizeof *find, 0)) && written == sizeof *find;
}
static bool archive_rewrite(u32 index, bool remove, const struct ShinyFind *edit,
                            const struct ShinyFind *append)
{
    const FS_Path current = path_for(ARCHIVE_PATH, sizeof ARCHIVE_PATH);
    const FS_Path backup = path_for(ARCHIVE_BACKUP, sizeof ARCHIVE_BACKUP);
    const FS_Path temp = path_for(ARCHIVE_TEMP, sizeof ARCHIVE_TEMP);
    Handle source;
    Handle output;
    bool ok = false;

    if (!recover_archive() ||
        R_FAILED(FSUSER_OpenFile(&source, archive, current, FS_OPEN_READ, 0)))
        goto done;

    struct ArchiveLayout old_layout;
    if (!archive_read_layout(source, &old_layout) ||
        (append ? old_layout.count == UINT32_MAX : index != UINT32_MAX && index >= old_layout.count) ||
        import_pending > UINT32_MAX - old_layout.count) goto close_source;
    struct ArchiveLayout new_layout = {
        old_layout.count + (append != NULL) - remove + import_pending, true, true, true,
        old_layout.typed || (append && append->random), old_layout.masked || (edit && edit->unknown)
    };
    for (unsigned i = 0; i < import_pending; ++i) {
        struct ShinyFind staged;
        if (!import_stage_read(i, &staged)) goto close_source;
        new_layout.typed |= staged.random;
        new_layout.masked |= staged.unknown != 0;
    }
    new_layout.typed |= new_layout.masked;

    FSUSER_DeleteFile(archive, temp);
    if (R_FAILED(FSUSER_OpenFile(&output, archive, temp, FS_OPEN_WRITE | FS_OPEN_CREATE, 0)))
        goto close_source;

    ok = R_SUCCEEDED(FSFILE_SetSize(output, archive_offset(new_layout, new_layout.count)));
    if (ok && new_layout.multi) {
        u32 written = 0;
        const struct CounterRecord *header = new_layout.masked ? &archive_v6_header :
            new_layout.typed ? &archive_v5_header : &archive_v4_header;
        ok = R_SUCCEEDED(FSFILE_Write(output, &written, 0, header, sizeof *header, 0)) &&
            written == sizeof *header;
    }
    for (u32 i = 0, j = 0; ok && i < old_layout.count; ++i) {
        struct ShinyFind find;
        ok = archive_read_record(source, old_layout, i, &find);
        if (!ok) break;
        if (i == index && (archive_foreign(&find) || (!remove && (!edit ||
            memcmp(edit->id, find.id, sizeof find.id) || edit->target != find.target ||
            edit->random != find.random || archive_phase(edit) != archive_phase(&find) ||
            !archive_fields_valid(edit))))) {
            ok = false;
            break;
        }
        if (i == index && remove) continue;
        if (i == index) {
            find.balls = edit->balls;
            find.encounters = edit->encounters;
            find.has_multi = edit->has_multi;
            find.multi = edit->multi;
            find.phase = edit->phase;
            find.time = edit->time;
            find.unknown = edit->unknown;
        }
        ok = archive_write_record(output, new_layout, j++, &find, 0);
    }
    if (ok && append) ok = archive_write_record(output, new_layout, old_layout.count, append, 0);
    for (unsigned i = 0; ok && i < import_pending; ++i) {
        struct ShinyFind staged;
        ok = import_stage_read(i, &staged) && archive_write_record(output, new_layout, old_layout.count + i, &staged, 0);
    }
    if (ok) ok = R_SUCCEEDED(FSFILE_Flush(output));
    if (R_FAILED(FSFILE_Close(output))) ok = false;

close_source:
    if (R_FAILED(FSFILE_Close(source))) ok = false;
    if (ok) {
        FSUSER_DeleteFile(archive, backup);
        ok = R_SUCCEEDED(FSUSER_RenameFile(archive, current, archive, backup));
        if (ok) {
            ok = R_SUCCEEDED(FSUSER_RenameFile(archive, temp, archive, current));
            if (!ok) recover_archive();
        }
    }

done:
    return ok;
}

bool archive_change_find(u32 index, bool remove, u32 encounters, u32 balls, bool edit_multi, u32 multi)
{
    if (!storage_ready) return false;
    LightLock_Lock(&counter_lock);
    struct ShinyFind find;
    bool ok = archive_read_find(index, &find) && !archive_foreign(&find);
    if (ok && !remove) {
        if (find.encounters != encounters) find.unknown &= ~UNKNOWN_ENCOUNTERS;
        if (find.balls != balls) find.unknown &= ~UNKNOWN_BALLS;
        find.encounters = encounters;
        find.balls = balls;
        if (edit_multi) {
            find.has_multi = true;
            find.multi = multi;
            find.unknown &= ~UNKNOWN_MULTI;
        }
    }
    if (ok) ok = archive_rewrite(index, remove, &find, NULL);
    LightLock_Unlock(&counter_lock);
    return ok;
}

bool archive_update_fields(u32 index, const struct ShinyFind *edited)
{
    if (!storage_ready || !edited || archive_foreign(edited)) return false;
    LightLock_Lock(&counter_lock);
    const bool ok = archive_rewrite(index, false, edited, NULL);
    LightLock_Unlock(&counter_lock);
    return ok;
}

static u32 displaced_recent_hunt(u32 target)
{
    for (unsigned i = 0; i < RECENT_HUNT_LIMIT; ++i)
        if (!recent_keys[i] || recent_keys[i] == target) return 0;
    return recent_keys[RECENT_HUNT_LIMIT - 1];
}

u32 archive_reactivation_displaced(u32 target)
{
    LightLock_Lock(&counter_lock);
    const u32 displaced = displaced_recent_hunt(target);
    LightLock_Unlock(&counter_lock);
    return displaced;
}

bool archive_reactivate_find(u32 index, const struct ShinyFind *expected, u32 displaced)
{
    if (!storage_ready || counter_battle_active()) return false;
    LightLock_Lock(&counter_lock);
    struct ShinyFind find;
    bool ok = expected && !archive_foreign(expected) && archive_read_find(index, &find) &&
              !archive_foreign(&find) && !memcmp(find.id, expected->id, sizeof find.id) &&
              find.target == expected->target && find.encounters == expected->encounters &&
              !archive_phase(&find) && !archive_phase(expected) && !find.random && !expected->random &&
              !(find.unknown & (UNKNOWN_ENCOUNTERS | UNKNOWN_MULTI)) && find.unknown == expected->unknown &&
              find.gender == expected->gender &&
              find.balls == expected->balls && find.has_multi == expected->has_multi &&
              find.multi == expected->multi && displaced_recent_hunt(find.target) == displaced;
    if (ok) {
        const struct HuntAction action = {.kind = ACTION_REACTIVATE, .find = find};
        ok = write_action(path_for(ACTION_PATH, sizeof ACTION_PATH), action);
        if (ok) {
            ok = archive_rewrite(index, true, NULL, NULL);
            if (!recover_hunt_action() && !recover_hunt_action()) {
                storage_ready = false;
                atomic_store(&save_status, COUNTER_WRITE_ERROR);
                ok = false;
            }
        }
    }
    LightLock_Unlock(&counter_lock);
    return ok;
}

#define STRUGGLE_PATH DATA_PATH("Einstellungen/verzweifler-warnung.dat")
static u32 struggle_generation;

bool load_struggle_warning(bool *enabled)
{
    if (!storage_ready) return false;
    LightLock_Lock(&counter_lock);
    u32 value = 0;
    const bool ok = load_record(path_for(STRUGGLE_PATH, sizeof STRUGGLE_PATH), &struggle_generation, &value)
        && value <= 1;
    if (ok) *enabled = value != 0;
    LightLock_Unlock(&counter_lock);
    return ok;
}

bool save_struggle_warning(bool enabled)
{
    if (!storage_ready) return false;
    LightLock_Lock(&counter_lock);
    const bool ok = save_record(path_for(STRUGGLE_PATH, sizeof STRUGGLE_PATH), &struggle_generation, enabled);
    LightLock_Unlock(&counter_lock);
    return ok;
}

#define RESET_SETTINGS_PATH DATA_PATH("Einstellungen/softreset.dat")
static u32 reset_settings_generation;

bool load_reset_settings(u32 *settings)
{
    if (!storage_ready) return false;
    LightLock_Lock(&counter_lock);
    const bool ok = load_record(path_for(RESET_SETTINGS_PATH, sizeof RESET_SETTINGS_PATH),
                                &reset_settings_generation, settings);
    LightLock_Unlock(&counter_lock);
    return ok;
}

bool save_reset_settings(u32 settings)
{
    if (!storage_ready) return false;
    LightLock_Lock(&counter_lock);
    const bool ok = save_record(path_for(RESET_SETTINGS_PATH, sizeof RESET_SETTINGS_PATH),
                                &reset_settings_generation, settings);
    LightLock_Unlock(&counter_lock);
    return ok;
}

#define LEGEND_ALERTS_PATH DATA_PATH("Einstellungen/legenden-hinweise.dat")
static u32 legend_alert_generation;
static bool legend_alerts_loaded;

bool load_shiny_alerts(u32 *flags)
{
    if (!storage_ready) return false;
    LightLock_Lock(&counter_lock);
    const FS_Path path = path_for(LEGEND_ALERTS_PATH, sizeof LEGEND_ALERTS_PATH);
    legend_alerts_loaded = load_record(path, &legend_alert_generation, flags) && *flags <= 3u;
    LightLock_Unlock(&counter_lock);
    return legend_alerts_loaded;
}

bool save_shiny_alerts(u32 flags)
{
    if (!storage_ready || !legend_alerts_loaded || flags > 3u) return false;
    LightLock_Lock(&counter_lock);
    const FS_Path path = path_for(LEGEND_ALERTS_PATH, sizeof LEGEND_ALERTS_PATH);
    const bool saved = save_record(path, &legend_alert_generation, flags);
    LightLock_Unlock(&counter_lock);
    return saved;
}


#define AP_WARNING_PATH DATA_PATH("Einstellungen/ap-warnung.dat")
static u32 ap_warning_generation;
bool load_ap_warning(u32 *flags)
{
    if (!storage_ready) return false;
    LightLock_Lock(&counter_lock);
    const bool ok = load_record(path_for(AP_WARNING_PATH, sizeof AP_WARNING_PATH),
                                &ap_warning_generation, flags) && *flags <= 3;
    LightLock_Unlock(&counter_lock);
    return ok;
}
bool save_ap_warning(u32 flags)
{
    if (!storage_ready || flags > 3) return false;
    LightLock_Lock(&counter_lock);
    const bool ok = save_record(path_for(AP_WARNING_PATH, sizeof AP_WARNING_PATH),
                                &ap_warning_generation, flags);
    LightLock_Unlock(&counter_lock);
    return ok;
}

static bool parse_decimal(const char *text, u64 maximum, u64 *value)
{
    if (!*text) return false;
    *value = 0;
    for (; *text; ++text) {
        if (*text < '0' || *text > '9') return false;
        unsigned digit = *text - '0';
        if (digit > maximum || *value > (maximum - digit) / 10) return false;
        *value = *value * 10 + digit;
    }
    return true;
}
static bool parse_import_record(char *line, struct ShinyFind *find, unsigned version)
{
    char *fields[15]; unsigned count = 0;
    const unsigned expected = version + 9;
    char *part = line;
    while (count < expected) {
        fields[count++] = part;
        char *sep = strchr(part, '|');
        if (!sep) break;
        *sep = 0; part = sep + 1;
        if (count == expected) return false;
    }
    if (count != expected || strcmp(fields[0], "FUND") || strlen(fields[1]) != 32 || !safe_device(fields[11])) return false;
    u32 id[4] = {0};
    for (unsigned i = 0; i < 32; ++i) {
        char c = fields[1][i];
        unsigned digit;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return false;
        id[i/8] = (id[i/8] << 4) | digit;
    }
    if (!(id[0] || id[1] || id[2] || id[3])) return false;
    const u64 limits[] = {0xfffff, UINT32_MAX, BALL_COUNT_MAX, GENDERLESS, PHASE_MAX, 1, UINT32_MAX, UINT64_MAX, 2};
    u64 v[9];
    for (unsigned i = 0; i < 9; ++i)
        if (!parse_decimal(fields[i+2], limits[i], &v[i])) return false;
    u32 key = v[0], phase = v[4];
    u64 mask = 0;
    if (version >= 6 && !parse_decimal(fields[14], 63, &mask)) return false;
    const bool is_phase = phase || (mask & UNKNOWN_PHASE);
    if ((!v[5] && v[6]) || (!is_phase && !valid_target(key)) ||
        (is_phase && ((hunt_method(key) != HUNT_WILD && hunt_method(key) != HUNT_SOS) ||
         !hunt_species(key) || hunt_species(key) > HUNT_SPECIES_MAX))) return false;
    *find = (struct ShinyFind){key, v[1], v[2], v[3], phase, v[5], v[6],
        {id[0], id[1], id[2], id[3]}, v[7], v[8], {0}, 0, false, mask};
    if (version >= 4) {
        u64 zone;
        if (!parse_decimal(fields[12], UINT32_MAX, &zone) ||
            (zone && !find_location_name(find->edition, zone))) return false;
        find->zone = zone;
    }
    if (version >= 5) {
        u64 kind;
        if (!parse_decimal(fields[13], 1, &kind)) return false;
        find->random = kind != 0;
    }
    if (strcmp(fields[11], "-")) strcpy(find->device, fields[11]);
    return archive_fields_valid(find);
}
static int duplicate_id(const struct ShinyFind *find, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) {
        struct ShinyFind staged;
        if (!import_stage_read(i, &staged)) return -1;
        if (!memcmp(staged.id, find->id, sizeof find->id)) return true;
    }
    u32 existing = 0;
    if (!archive_find_count(&existing)) return -1;
    for (u32 i = 0; i < existing; ++i) {
        struct ShinyFind old;
        if (!archive_read_find(i, &old)) return -1;
        if (!memcmp(old.id, find->id, sizeof find->id)) return true;
    }
    return false;
}
static bool read_import_file(FS_Path path, unsigned *count, u32 *duplicates)
{
    Handle input;
    if (R_FAILED(FSUSER_OpenFile(&input, archive, path, FS_OPEN_READ, 0))) return false;
    u64 size = 0, off = 0; u32 got = 0;
    char line[512], buffer[1024]; unsigned length = 0;
    bool first = true, archive_section = false, ended = false, expecting_record = false;
    unsigned version = 0;
    bool ok = R_SUCCEEDED(FSFILE_GetSize(input, &size)) && size > 0;
    while (ok && off < size) {
        ok = R_SUCCEEDED(FSFILE_Read(input, &got, off, buffer, sizeof buffer)) && got;
        if (!ok) break;
        off += got;
        for (unsigned j = 0; ok && j < got; ++j) {
            char c = buffer[j];
            if (c == '\r') continue;
            if (c != '\n') {
                if (!c || length == sizeof line - 1) { ok = false; break; }
                line[length++] = c; continue;
            }
            line[length] = 0;
            if (first) {
                version = !strcmp(line, "SHINYHELFER-ARCHIV-6") ? 6 :
                          !strcmp(line, "SHINYHELFER-ARCHIV-5") ? 5 :
                          !strcmp(line, "SHINYHELFER-ARCHIV-4") ? 4 :
                          !strcmp(line, "SHINYHELFER-ARCHIV-3") ? 3 : 0;
                ok = version != 0;
                first = false;
            }
            else if (!archive_section && !ended && !strcmp(line, "Archiv")) archive_section = true;
            else if (archive_section && !strcmp(line, "ENDE-FUNDE")) {
                ok = !expecting_record; archive_section = false; ended = true;
            } else if (archive_section && !strncmp(line, "FUND|", 5)) {
                struct ShinyFind find;
                ok = expecting_record && parse_import_record(line, &find, version);
                expecting_record = false;
                const int duplicate = ok ? duplicate_id(&find, *count) : -1;
                if (ok && duplicate > 0) ++*duplicates;
                else if (ok && duplicate == 0 && *count < UINT32_MAX) {
                    ok = import_stage_write(*count, &find);
                    if (ok) ++*count;
                } else ok = false;
            } else if (archive_section && strcmp(line, "Keine Funde")) {
                ok = !expecting_record && (strstr(line, " | Begegnungen: ") != NULL ||
                      (version >= 5 && strstr(line, " | Zufallsfund | ") != NULL));
                expecting_record = true;
            } else if (archive_section && expecting_record) ok = false;
            length = 0;
        }
    }
    FSFILE_Close(input);
    return ok && !first && ended && !length;
}
bool archive_import(bool commit, struct ArchiveImport *summary)
{
    memset(summary, 0, sizeof *summary);
    if (!storage_ready) return false;
    LightLock_Lock(&counter_lock);
    bool ok = recover_archive() && (!commit || ensure_metadata());
    char folder[160];
    named_path(folder, "", "Import");
    if (ok) FSUSER_CreateDirectory(archive, fsMakePath(PATH_ASCII, folder), 0);
    const FS_Path staging_path = path_for(DATA_PATH("Import/import-staging.tmp"), sizeof DATA_PATH("Import/import-staging.tmp"));
    import_staging = 0;
    if (ok) {
        FSUSER_DeleteFile(archive, staging_path);
        ok = R_SUCCEEDED(FSUSER_OpenFile(&import_staging, archive, staging_path, FS_OPEN_READ | FS_OPEN_WRITE | FS_OPEN_CREATE, 0));
    }
    Handle dir;
    if (ok) ok = R_SUCCEEDED(FSUSER_OpenDirectory(&dir, archive, fsMakePath(PATH_ASCII, folder)));
    unsigned count = 0;
    Handle report = 0; u64 report_offset = 0;
    const FS_Path report_path = path_for(DATA_PATH("Import/Importfehler.txt"), sizeof DATA_PATH("Import/Importfehler.txt"));
    if (ok && R_SUCCEEDED(FSUSER_OpenFile(&report, archive, report_path, FS_OPEN_CREATE | FS_OPEN_WRITE, 0)))
        FSFILE_SetSize(report, 0);
    if (ok) {
        FS_DirectoryEntry entry;
        u32 read; Result directory_result;
        while (R_SUCCEEDED(directory_result = FSDIR_Read(dir, &read, 1, &entry)) && read) {
            unsigned n = 0;
            while (n < sizeof entry.name / sizeof entry.name[0] && entry.name[n]) ++n;
            if (entry_name_equals(&entry, "Importfehler.txt")) continue;
            if (n < 4 || n == sizeof entry.name / sizeof entry.name[0] ||
                entry.name[n-4] != '.' || (entry.name[n-3] | 32) != 't' ||
                (entry.name[n-2] | 32) != 'x' || (entry.name[n-1] | 32) != 't' ||
                (entry.attributes & FS_ATTRIBUTE_DIRECTORY)) continue;
            ++summary->files;
            u16 full_path[512];
            unsigned prefix = strlen(folder);
            for (unsigned i = 0; i < prefix; ++i) full_path[i] = folder[i];
            full_path[prefix++] = '/';
            memcpy(full_path + prefix, entry.name, (n + 1) * sizeof(u16));
            FS_Path path = {PATH_UTF16, (prefix + n + 1) * sizeof(u16), full_path};
            unsigned before = count; u32 duplicates = summary->duplicates;
            if (!read_import_file(path, &count, &summary->duplicates)) {
                count = before; summary->duplicates = duplicates;
                ++summary->invalid;
                unsigned shown = n < sizeof summary->last_bad - 1 ? n : sizeof summary->last_bad - 1;
                for (unsigned i = 0; i < shown; ++i)
                    summary->last_bad[i] = entry.name[i] < 128 ? entry.name[i] : '?';
                summary->last_bad[shown] = 0;
                if (report) {
                    u8 name[800];
                    ssize_t length = utf16_to_utf8(name, entry.name, sizeof name - 1);
                    if (length >= 0 && (size_t)length < sizeof name) {
                        name[length] = 0;
                        export_line(report, &report_offset, (const char *)name);
                    } else export_line(report, &report_offset, summary->last_bad);
                    export_line(report, &report_offset, "\r\n");
                }
            }
        }
        ok = R_SUCCEEDED(directory_result) && R_SUCCEEDED(FSDIR_Close(dir));
        summary->added = count;
        if (ok && commit && count) {
            ok = backup_archive(true);
            if (ok) {
                import_pending = count;
                ok = archive_rewrite(UINT32_MAX, false, NULL, NULL);
                import_pending = 0;
            }
        }
    }
    if (report) FSFILE_Close(report);
    if (import_staging) { FSFILE_Close(import_staging); import_staging = 0; }
    FSUSER_DeleteFile(archive, staging_path);
    LightLock_Unlock(&counter_lock);
    return ok;
}
