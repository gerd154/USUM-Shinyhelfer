#include <3ds.h>
#include "font6x10X11.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include "counter.h"
#include "edition.h"

bool ultra_sun;
u32 resume_write_volume;
u32 resume_sos_lottery;
u32 resume_gift_place;

#define EDITION_ADDRESS(moon, sun) (ultra_sun ? (sun) : (moon))

#define PRESENT_ADDRESS 0x279A94u
#define HID_MAP_ADDRESS 0x172228u
#define PLUGIN_HEADER 0x07000000u
#define CURRENT_PROCESS 0xFFFF8001u

extern void present_hook(void);
extern void map_hook(void);
extern void game_input_hook(void);
extern void observe_wild_party(void);
extern void capture_animation_hook(void);
extern void move_category_hook(void);
extern void finish_wild_battle_hook(void);
extern int original_sos_lottery(void *, void *, void *, u32, u32);
static bool sos_hook_available;
static bool gift_hook_available;
extern void original_gift_place(void *, const void *, u32, u32, u32, u32, u8 *);
extern u32 code_physical_address(u32 address);
extern void invalidate_instruction_cache(void);
extern Result duplicate_service_session(u32 op, Handle *out, const char *name);
const volatile u32 *volatile pad_state;

static bool shown;
static u32 previous_keys;
enum MenuItem {
    MENU_SOUND, MENU_ADVANCED, MENU_TARGET, MENU_FOUND, MENU_ARCHIVE,
    MENU_STATISTICS, MENU_OPTIONS
};
enum HuntOption { OPTION_ABORT, OPTION_COUNTER, OPTION_SHARED, OPTION_COUNTING };
static enum HuntOption hunt_option;
static bool viewing_hunt_options;
static enum MenuItem selected_item;
enum AdvancedItem { ADV_MULTI, ADV_POPUP, ADV_SOUND, ADV_STRUGGLE, ADV_FORCE, ADV_RESET_KEY, ADV_REMAP, ADV_RESET_GUARD, ADV_REBOOT };
static enum AdvancedItem advanced_item;
enum RebootState { REBOOT_CLOSED, REBOOT_CONFIRM, REBOOT_PENDING, REBOOT_BACKUP_ERROR,
                   REBOOT_SERVICE_ERROR, REBOOT_SENT };
static enum RebootState reboot_state;
static bool reboot_yes;
static Result reboot_result;
static bool viewing_advanced;
static bool viewing_multihunt;
static unsigned multihunt_row;
static bool multihunt_error;
static bool confirming_multi;
static bool choosing_mode;
static bool mode_draft;
static u32 multi_target;
static u32 multi_draft;
static struct MultihuntSettings multi_pending;
static bool reset_remap_enabled;
static bool reset_guard_enabled;
static bool reset_settings_error;
static unsigned reset_key_choice;
static atomic_bool enemy_shiny;
static bool reset_key_armed;
#define RESET_HOLD_SAMPLES 3u
static unsigned reset_samples;
static u32 reset_output;
static atomic_bool confirming_reset;
static const struct { u32 bit; const char *name; } reset_keys[] = {
    {0, "KEINE"}, {KEY_SELECT, "SELECT"}, {KEY_START, "START"},
    {KEY_A, "A"}, {KEY_B, "B"}, {KEY_X, "X"}, {KEY_Y, "Y"},
    {KEY_L, "L"}, {KEY_R, "R"}, {KEY_DUP, "HOCH"}, {KEY_DDOWN, "RUNTER"},
    {KEY_DLEFT, "LINKS"}, {KEY_DRIGHT, "RECHTS"}, {KEY_ZL, "ZL"}, {KEY_ZR, "ZR"},
};
#define RESET_KEYS_COUNT (sizeof reset_keys / sizeof reset_keys[0])
#define RESET_COMBO (KEY_L | KEY_R | KEY_START)
#define RESET_REMAP_FLAG BIT(8)
#define RESET_GUARD_FLAG BIT(9)
static bool confirming_force;
static const char force_phrase[] = "ICH BIN EIN CHEATER";
static char force_input[sizeof force_phrase];
static void toggle_forced_shiny(void);
static atomic_bool struggle_enabled;
static bool struggle_settings_error;
static bool struggle_hook_available;
static bool early_shiny_available;
static bool early_sound_available;
static bool battle_finish_available;

static bool reset_guard_available(void)
{
    return early_shiny_available && battle_finish_available && sos_hook_available;
}

static void change_reset_settings(unsigned choice, bool remap, bool guard)
{
    const u32 value = choice | (remap ? RESET_REMAP_FLAG : 0) | (guard ? RESET_GUARD_FLAG : 0);
    reset_settings_error = !save_reset_settings(value);
    if (!reset_settings_error) {
        reset_key_choice = choice;
        reset_remap_enabled = remap;
        reset_guard_enabled = guard;
    }
}
enum ShinyAlert { ALERT_POPUP = 1u, ALERT_SOUND = 2u };
static atomic_uint shiny_alerts;
static bool alert_storage_error;
static atomic_uint notice_pending;
static u32 popup_key;
static u64 popup_deadline;
static bool editing_counter;
static bool choosing_counter;
enum EditableCounter { EDIT_ENCOUNTERS, EDIT_BALLS, EDIT_PHASES, EDIT_SOS_CHAIN, EDIT_MULTI };
static enum EditableCounter editable_counter;
static bool phase_edit_error;
static bool chain_edit_error;
static bool viewing_recent;
enum RecentAction { RECENT_BROWSE, RECENT_OPTIONS, RECENT_EDIT, RECENT_DELETE };
static enum RecentAction recent_action;
static unsigned recent_option;
static u32 recent_draft;
static bool confirming_abort;
static bool confirming_auto;
enum SwitchOption { SWITCH_ARCHIVE, SWITCH_SKIP, SWITCH_CANCEL };
static enum SwitchOption switch_option;
static bool confirming_switch, switch_error;
static struct BattleChange battle_change;
static bool battle_switch, battle_confirm, battle_delete;
static u32 switch_target; // Zero means enabling automatic selection.
static u32 auto_previous_target;
static u32 auto_displaced;
static u32 congratulated_target;
static u64 congratulations_deadline;
static bool abort_error;
static bool abort_delete, abort_confirm_action;
static u32 abort_displaced;
static bool counting_error;
static unsigned recent_index;
static unsigned recent_count;
static u32 recent_keys[RECENT_HUNT_LIMIT];
static u32 recent_counts[RECENT_HUNT_LIMIT];
static u32 recent_multi[RECENT_HUNT_LIMIT];
static bool recent_has_multi[RECENT_HUNT_LIMIT];
enum RecentOption { RECENT_RESUME, RECENT_ENCOUNTERS, RECENT_MULTI, RECENT_REMOVE };
static bool confirming_find;
static u32 gender_target;
static enum HuntGender gender_choice;
static bool choosing_gender;
static atomic_uint captured_gender;
static atomic_uint captured_gender_target;
static bool successful_throw;
static atomic_bool extra_prompt;
static bool extra_save_error;
enum ExtraFlags { EXTRA_PAUSED = 1, EXTRA_ROLE = 2, EXTRA_DITTO = 4 };
static u32 extra_flags;
static u32 static_encounter;
static bool choosing_static;
static bool battle_target_match;
static bool battle_field_dynamic;
static struct ShinyFind pending_extra;
// An opponent keeps its role from its first appearance for the entire battle.
enum OpponentRole { ROLE_UNKNOWN, ROLE_FIRST, ROLE_HELPER };
struct EncounterIdentity {
    u32 ec, pid, species, form;
    enum HuntGender gender;
    bool identity_known, shiny;
    enum OpponentRole role;
};
static struct { struct EncounterIdentity mon; struct ShinyFind find; u32 owner; } phase_candidates[32];
static unsigned phase_candidate_count;
static struct EncounterIdentity sole_opponent;
static bool sole_opponent_shiny;
static bool unambiguous_opponent;
static struct EncounterIdentity battle_opponents[32];
static unsigned battle_opponent_count;
static struct EncounterIdentity transferred_opponent;
static bool transfer_observed, transferred_shiny;
static LightLock phase_lock;
static bool viewing_archive;
enum ArchiveAction { ARCHIVE_BROWSE, ARCHIVE_ACTIONS, ARCHIVE_EDIT, ARCHIVE_REACTIVATE, ARCHIVE_DELETE, ARCHIVE_NAME, ARCHIVE_DEVICE_NAME, ARCHIVE_IMPORT_PREVIEW, ARCHIVE_IMPORT_RESULT };
static enum ArchiveAction archive_action;
enum ArchiveOption { ARCHIVE_ENCOUNTERS, ARCHIVE_MULTI, ARCHIVE_BALLS, ARCHIVE_RESUME, ARCHIVE_REMOVE, ARCHIVE_DEVICE, ARCHIVE_EXPORT, ARCHIVE_IMPORT, ARCHIVE_PHASE, ARCHIVE_TIME, ARCHIVE_OPTION_COUNT };
static enum ArchiveOption archive_option;
static bool archive_action_error;
static int archive_export_status;
static char exported_name[EXPORT_FILENAME_SIZE];
static bool archive_both, archive_read_only, archive_other_error;
static bool archive_keyboard_visible;
static u32 archive_draft;
static bool draft_unknown;
static unsigned time_parts[5], time_field;
static u32 time_mask;
static const enum ArchiveOption archive_order[] = {
    ARCHIVE_ENCOUNTERS, ARCHIVE_MULTI, ARCHIVE_BALLS, ARCHIVE_PHASE, ARCHIVE_TIME,
    ARCHIVE_RESUME, ARCHIVE_REMOVE, ARCHIVE_DEVICE, ARCHIVE_EXPORT, ARCHIVE_IMPORT
};
static u32 archive_number_mask(void)
{
    if (archive_option == ARCHIVE_PHASE) return UNKNOWN_PHASE;
    if (archive_option == ARCHIVE_BALLS) return UNKNOWN_BALLS;
    return archive_option == ARCHIVE_MULTI ? UNKNOWN_MULTI : UNKNOWN_ENCOUNTERS;
}
static u32 archive_displaced;

static bool archive_error;
static u32 archive_count;
static u32 archive_index;
static struct ShinyFind visible_find;

#define SEARCH_SIZE 18u
static char archive_query[SEARCH_SIZE];
static char file_name[24];
static struct ArchiveImport import_summary;
static bool name_editing(void) { return shown && viewing_archive && (archive_action == ARCHIVE_NAME || archive_action == ARCHIVE_DEVICE_NAME); }

static u32 archive_matches;
static u32 archive_ordinal;
static u32 archive_previous;
static u32 archive_next;

static bool archive_option_visible(enum ArchiveOption option)
{
    if (option >= ARCHIVE_DEVICE && option <= ARCHIVE_IMPORT) return true;
    if (!archive_matches || archive_error || archive_read_only) return false;
    if (option == ARCHIVE_TIME) return true;
    if (visible_find.random) return option == ARCHIVE_BALLS || option == ARCHIVE_REMOVE;
    if (option == ARCHIVE_PHASE) return archive_phase(&visible_find);
    if (option == ARCHIVE_RESUME) return !archive_phase(&visible_find) &&
        !(visible_find.unknown & (UNKNOWN_ENCOUNTERS | UNKNOWN_MULTI));
    if (option == ARCHIVE_MULTI) return visible_find.has_multi || multihunt_settings().enabled;
    return true;
}
static bool archive_phases_only;
// An empty name is a real filter. A separate flag selects all devices.
static bool device_filter, has_next_device, has_previous_device;
static char selected_device[24], next_device[24], previous_device[24];
enum ArchiveFilter { FILTER_ALL, FILTER_LEGEND, FILTER_BEAST, FILTER_WILD,
                     FILTER_SOS, FILTER_STATIC, FILTER_STARTER, FILTER_GIFT, FILTER_COUNT };
static enum ArchiveFilter archive_filter;
static const char *const archive_filter_labels[] = {
    "ALLE", "LEGENDEN", "ULTRABESTIEN", "WILD", "SOS", "STATIC", "STARTER", "GESCHENKE",
};

static void refresh_archive(u32 preferred);

static bool return_to_devices;
static char statistics_device[24];

static void reset_archive_filters(void)
{
    archive_export_status = 0;
    archive_keyboard_visible = false;
    archive_action = ARCHIVE_BROWSE;
    archive_action_error = false;
    archive_query[0] = 0;
    archive_filter = FILTER_ALL;
    archive_phases_only = false;
    device_filter = false;
    archive_both = true;
}

static void open_archive(u32 preferred)
{
    viewing_archive = true;
    return_to_devices = false;
    reset_archive_filters();
    refresh_archive(preferred);
}
static bool choosing_target;
static bool target_error;
enum TargetChoice { CHOICE_AUTO, CHOICE_MANUAL, CHOICE_LOCATION };
static enum TargetChoice target_choice;
static bool choosing_local;
static unsigned draft_target;
static bool choosing_species;
enum TargetGroup { TARGET_WARP, TARGET_WILD, TARGET_SOS, TARGET_STATIC, TARGET_RECENT };
enum TargetPage { TARGET_ROOT, TARGET_WARP_MENU, TARGET_STATIC_MENU, TARGET_METHOD };
static enum TargetGroup target_group;
static enum TargetPage target_page;
static unsigned target_submenu;
enum StaticMenu { STATIC_STARTER, STATIC_ENCOUNTER, STATIC_GIFT };
static bool auto_searching(void)
{
    return counter_auto_target(HUNT_LEGEND) || counter_auto_target(HUNT_BEAST) ||
           counter_auto_target(HUNT_WILD) || counter_auto_target(HUNT_SOS);
}
static u32 gift_choice;
static enum HuntMethod menu_method;
static bool touch_held;
static atomic_uint struggle_warnings;
static atomic_uint ap_warnings, ap_flags, ap_sound_pending;
static atomic_bool ap_playing;
static bool viewing_ap;
static bool ap_settings_error;
static unsigned ap_row;
static u32 pp_module, pp_player_side;
static atomic_bool pp_context_ready;
static bool pp_hook_checked;
struct ApWarning {
    u32 key, identity;
    unsigned slot;
    bool same_kind;
};
static struct ApWarning ap_queue[20];
static unsigned ap_head;
static const u8 *pp_actor[20];
static LightLock pp_lock;
static const void *pp_seen[20];
static u32 pp_seen_id[20];
static bool pp_warned[20];
u32 resume_pp_consume, resume_active_pp_consume;
extern void pp_consume_hook(void);
extern void active_pp_consume_hook(void);
extern void flush_code_range(volatile void *address, u32 size);
static volatile u32 *writable_code(u32 address, u32 first, u32 second);

static atomic_uint capture_command_state;
static bool struggle_warning_active(void) { return atomic_load(&struggle_warnings) != 0 || atomic_load(&ap_warnings) != 0; }

static void dismiss_struggle_warning(void)
{
    unsigned count = atomic_load(&struggle_warnings);
    while (count) {
        if (atomic_compare_exchange_weak(&struggle_warnings, &count, count - 1)) return;
    }
    LightLock_Lock(&pp_lock);
    if (atomic_load(&ap_warnings)) {
        ap_head = (ap_head + 1) % (sizeof ap_queue / sizeof ap_queue[0]);
        atomic_fetch_sub(&ap_warnings, 1);
    }
    LightLock_Unlock(&pp_lock);
}
static char search_query[SEARCH_SIZE];
static u32 search_matches[HUNT_SPECIES_MAX + HUNT_SOS_VARIANTS];
static unsigned search_count;
static unsigned search_hint_count;
static struct SearchHint {
    u32 key;
    unsigned categories;
    u16 caller;
} search_hint;
struct LocationEncounter { u16 pokemon, caller; };
struct LocationZone { const char *name; u16 first, count; };
#include "location_data.inc"
#include "location_data_sun.inc"

#define COUNT(array) (sizeof (array) / sizeof (array)[0])
#define ACTIVE_ZONES (ultra_sun ? sun_location_zones : location_zones)
#define ACTIVE_ENCOUNTERS (ultra_sun ? sun_location_encounters : location_encounters)
#define ZONE_COUNT (ultra_sun ? COUNT(sun_location_zones) : COUNT(location_zones))
#define ENCOUNTER_COUNT (ultra_sun ? COUNT(sun_location_encounters) : COUNT(location_encounters))

struct EvolutionHint { u16 key, source; const char *condition; };
#include "search_data.inc"
static u16 search_hints[sizeof searchable_pokemon / sizeof searchable_pokemon[0]];

enum AcquisitionKind {
    ACQUIRE_WILD, ACQUIRE_SOS, ACQUIRE_LEGEND, ACQUIRE_BEAST,
    ACQUIRE_STATIC, ACQUIRE_GIFT, ACQUIRE_OTHER, ACQUIRE_EVENT
};
enum AcquisitionFlags { EDITION_SUN = 1, EDITION_MOON = 2, ACQUIRE_OUTSIDE = 4 };
struct Acquisition { u16 place, caller; u8 kind, editions; };
struct AcquisitionIndex { u16 key, first, count; u8 flags; };
#include "acquisition_data.inc"

_Static_assert(sizeof evolution_hints / sizeof evolution_hints[0] ==
               sizeof evolution_editions / sizeof evolution_editions[0],
               "Evolution and edition tables must correspond");

static struct ManualResult { u16 id; bool selectable; } manual_results[
    sizeof searchable_pokemon / sizeof searchable_pokemon[0]];
static unsigned manual_count;
static unsigned detail_page;
static unsigned detail_pages = 1;


#define UNKNOWN_ZONE UINT32_MAX
static u32 current_zone = UNKNOWN_ZONE;
static atomic_uint last_field_zone = UNKNOWN_ZONE;
static atomic_uint battle_zone = UNKNOWN_ZONE;
static atomic_uint last_field_tick;

const char *find_location_name(u32 edition, u32 zone)
{
    // A stored zone is one-based, leaving zero for an unknown place.
    if (!zone || !edition || edition > 2) return NULL;
    const struct LocationZone *zones = edition == 1 ? sun_location_zones : location_zones;
    const unsigned count = edition == 1 ? COUNT(sun_location_zones) : COUNT(location_zones);
    return zone <= count ? zones[zone - 1].name : NULL;
}
enum LocationOccurrence { LOCATION_WILD = 1, LOCATION_ALLY = 2 };
static u16 search_callers[HUNT_SPECIES_MAX + HUNT_SOS_VARIANTS];
static u8 search_occurrences[HUNT_SPECIES_MAX + HUNT_SOS_VARIANTS];

static const struct AcquisitionIndex *find_acquisition(u16 id)
{
    unsigned first = 0, end = sizeof acquisition_index / sizeof acquisition_index[0];
    while (first < end) {
        const unsigned mid = first + (end - first) / 2;
        if (acquisition_index[mid].key < id) first = mid + 1;
        else end = mid;
    }
    return first < sizeof acquisition_index / sizeof acquisition_index[0] &&
        acquisition_index[first].key == id ? &acquisition_index[first] : NULL;
}

static bool location_method(void)
{
    return menu_method == HUNT_WILD || menu_method == HUNT_SOS;
}

static const struct LocationZone *location_zone(void)
{
    return current_zone < ZONE_COUNT &&
        ACTIVE_ZONES[current_zone].name ? &ACTIVE_ZONES[current_zone] : NULL;
}

static bool readable_location(u32 address)
{
    if (address < 0x100000u || (address & 3u)) return false;
    MemInfo memory;
    PageInfo page;
    return R_SUCCEEDED(svcQueryMemory(&memory, &page, address)) &&
        (memory.perm & MEMPERM_READ) && memory.size >= 4 &&
        address >= memory.base_addr && address - memory.base_addr <= memory.size - 4;
}

static u32 location_word(u32 base, u32 offset)
{
    if (!base || base > UINT32_MAX - offset || !readable_location(base + offset)) return 0;
    return *(const volatile u32 *)(base + offset);
}

static u32 read_current_zone(void)
{
    // The getter, manager and vtable addresses match in both local 1.0 editions.
    if (location_word(0x001048b4u, 0) != 0xe59f0004u ||
        location_word(0x001048b4u, 12) != 0x006a3984u) return UNKNOWN_ZONE;
    const u32 manager = location_word(0x006a3984u, 0);
    const u32 field = location_word(manager, 0x24);
    const u32 location = location_word(manager, 0x2c);
    const u32 models = location_word(field, 0xcc);
    const u32 player = location_word(models, 0x0c);
    const u32 work = location_word(location, 0x88);
    if (location_word(models, 0) != 0x0064a5e0u ||
        location_word(player, 0) != 0x0064a4f0u ||
        location_word(work, 0x18) != player ||
        !work || work > UINT32_MAX - 0x1c || !readable_location(work + 0x1c))
        return UNKNOWN_ZONE;
    const u32 zone = location_word(work, 0x1c);
    if ((location_word(location, 0x7c) & 0xffffu) != zone ||
        zone >= ZONE_COUNT || !ACTIVE_ZONES[zone].name) return UNKNOWN_ZONE;
    return zone;
}

static bool matches_name(const char *text, const char *query)
{
    if (!*query) return true;
    for (; *text; ++text) {
        const char *a = text;
        const char *b = query;
        while (*a && *b) {
            if (*a < 'A' || *a > 'Z') { ++a; continue; }
            if (*a != *b) break;
            ++a;
            ++b;
        }
        if (!*b) return true;
    }
    return false;
}

static enum ArchiveFilter archive_method(u32 target)
{
    const enum HuntMethod method = hunt_method(target);
    if (method == HUNT_GIFT) return gift_is_starter(target) ? FILTER_STARTER : FILTER_GIFT;
    if (method == HUNT_WILD) return FILTER_WILD;
    if (method == HUNT_SOS) return FILTER_SOS;
    if (method == HUNT_STATIC) return FILTER_STATIC;
    const unsigned species = target & 1023u;
    return method == HUNT_BEAST || (species >= 793 && species <= 799)
        ? FILTER_BEAST : FILTER_LEGEND;
}

struct ArchiveScan {
    const u32 *id;
    u32 preferred;
    u32 first;
    u32 last;
    u32 before;
    u32 after;
};

static void scan_archive_find(u32 index, const struct ShinyFind *find, bool other, void *data)
{
    struct ArchiveScan *scan = data;
    ++archive_count;
    const int order = strcmp(find->device, selected_device);
    if ((!device_filter || order > 0) &&
        (!has_next_device || strcmp(find->device, next_device) < 0)) {
        strcpy(next_device, find->device);
        has_next_device = true;
    }
    if ((!device_filter || order < 0) &&
        (!has_previous_device || strcmp(find->device, previous_device) > 0)) {
        strcpy(previous_device, find->device);
        has_previous_device = true;
    }
    if (device_filter && order) return;
    if (archive_phases_only && !archive_phase(find)) return;
    if (archive_filter != FILTER_ALL && archive_method(find->target) != archive_filter) return;
    char name[32];
    if (!matches_name(hunt_name(find->target, name), archive_query)) return;

    if (scan->id && !memcmp(scan->id, find->id, sizeof find->id))
        scan->preferred = index;
    ++archive_matches;
    if (scan->first == UINT32_MAX) scan->first = index;
    scan->last = index;
    if (index <= scan->preferred) {
        if (archive_ordinal) scan->before = archive_index;
    } else if (archive_ordinal) {
        if (scan->after == UINT32_MAX) scan->after = index;
        return;
    }
    archive_index = index;
    archive_ordinal = archive_matches;
    archive_read_only = other || archive_foreign(find);
    visible_find = *find;
    if (other && !visible_find.edition) visible_find.edition = ultra_sun ? 2 : 1;
}

static void scan_archive(u32 preferred, const u32 *id)
{
    struct ArchiveScan scan = {id, preferred, UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
    archive_count = archive_matches = archive_ordinal = 0;
    has_next_device = has_previous_device = false;
    archive_read_only = false;
    archive_error = !archive_visit_finds(scan_archive_find, &scan, archive_both, &archive_other_error);
    archive_previous = scan.before == UINT32_MAX ? scan.last : scan.before;
    archive_next = scan.after == UINT32_MAX ? scan.first : scan.after;
}

static void refresh_archive(u32 preferred)
{
    scan_archive(preferred, NULL);
}

static void change_device_filter(bool backwards)
{
    device_filter = backwards ? has_previous_device : has_next_device;
    if (device_filter) strcpy(selected_device, backwards ? previous_device : next_device);
    refresh_archive(0);
}

static bool congratulations_active(void)
{
    return congratulated_target && svcGetSystemTick() < congratulations_deadline;
}

static bool archive_search_open(void)
{
    return shown && viewing_archive && archive_action == ARCHIVE_BROWSE &&
        archive_keyboard_visible && !congratulations_active();
}

static bool table_target_selection(void)
{
    return menu_method == HUNT_LEGEND || menu_method == HUNT_BEAST || menu_method == HUNT_GIFT;
}

static bool exact_search_name(const char *text)
{
    const char *query = search_query;
    for (; *text; ++text) {
        if (*text >= 'A' && *text <= 'Z' && *text != *query++) return false;
    }
    return !*query;
}

static unsigned name_rank(const char *name)
{
    if (!search_query[0]) return 1;
    if (exact_search_name(name)) return 1;
    const char *species = !strncmp(name, "ALOLA-", 6) ? name + 6 : name;
    const size_t query_length = strlen(search_query);
    if (!strncmp(name, search_query, query_length) ||
        !strncmp(species, search_query, query_length)) return 2;
    return matches_name(name, search_query) ? 3 : 0;
}

static void refresh_manual_results(void)
{
    manual_count = 0;
    draft_target = detail_page = 0;
    detail_pages = 1;

    for (unsigned rank = 1; rank <= 3; ++rank) {
        for (unsigned i = 0; i < sizeof searchable_pokemon / sizeof searchable_pokemon[0]; ++i) {
            const u16 id = searchable_pokemon[i];
            char label[32];
            if (name_rank(hunt_name(id, label)) != rank) continue;
            const struct AcquisitionIndex *entry = find_acquisition(id);
            bool selectable = false;
            if (entry && menu_method == HUNT_SOS) {
                for (unsigned j = 0; j < entry->count; ++j) {
                    const struct Acquisition row = acquisition_rows[entry->first + j];
                    if (row.kind == ACQUIRE_SOS && (row.editions & (ultra_sun ? EDITION_SUN : EDITION_MOON))) {
                        selectable = true;
                        break;
                    }
                }
            } else if (menu_method == HUNT_WILD) {
                for (unsigned j = 0; j < hunt_list_count(HUNT_WILD); ++j) {
                    if (hunt_list_key(HUNT_WILD, j) == hunt_key(HUNT_WILD, id & 1023u, id >> 10)) {
                        selectable = true;
                        break;
                    }
                }
            }
            manual_results[manual_count++] = (struct ManualResult){id, selectable};
        }
    }
}

static bool same_search_form(u32 first, u32 second)
{
    return (first & 0xffffu) == (second & 0xffffu);
}

static void refresh_search_hints(void)
{
    if (!search_query[0]) return;
    const bool expanded = location_method();
    const unsigned count = expanded ? sizeof searchable_pokemon / sizeof searchable_pokemon[0]
                                    : hunt_list_count(HUNT_SOS);
    for (unsigned i = 0; i < count; ++i) {
        char label[32];
        const u16 key = expanded ? searchable_pokemon[i] : hunt_list_key(HUNT_SOS, i) & 0xffffu;
        const char *name = hunt_name(key, label);
        if (!matches_name(name, search_query)) continue;
        bool selectable = false;
        for (unsigned j = 0; j < search_count; ++j) {
            const u32 result = search_matches[j];
            if (same_search_form(key, result) ||
                (menu_method == HUNT_STATIC && (key & 0xffffu) == (result & 1023u))) {
                selectable = true;
                break;
            }
        }
        if (selectable) continue;
        if (exact_search_name(name) && search_hint_count) {
            search_hints[search_hint_count++] = search_hints[0];
            search_hints[0] = key;
        } else {
            search_hints[search_hint_count++] = key;
        }
    }
}

static struct SearchHint describe_search_hint(u32 key)
{
    struct SearchHint hint = {key, 0, 0};
    for (unsigned method = HUNT_LEGEND; method <= HUNT_BEAST; ++method) {
        if (method == HUNT_SOS) continue;
        for (unsigned i = 0; i < hunt_list_count(method); ++i) {
            const u32 result = hunt_list_key(method, i);
            if (!result) continue;
            const bool matches = method == HUNT_STATIC
                ? (result & 1023u) == (key & 0xffffu)
                : same_search_form(result, key);
            if (!matches) continue;
            hint.categories |= 1u << method;
            break;
        }
    }
    for (unsigned i = 0; i < ENCOUNTER_COUNT; ++i) {
        const struct LocationEncounter row = ACTIVE_ENCOUNTERS[i];
        if (!row.caller || !same_search_form(row.pokemon, key)) continue;
        hint.categories |= 1u << HUNT_SOS;
        if (row.caller != row.pokemon) {
            hint.caller = row.caller;
            break;
        }
    }
    return hint;
}

static void refresh_targets(u32 preferred)
{
    if (!choosing_local && location_method()) {
        refresh_manual_results();
        return;
    }
    search_count = 0;
    search_hint_count = 0;
    draft_target = 0;
    if (choosing_local) {
        const struct LocationZone *zone = location_zone();
        if (!zone) return;
        for (unsigned i = 0; i < zone->count; ++i) {
            const struct LocationEncounter row = ACTIVE_ENCOUNTERS[zone->first + i];
            const bool ally = row.caller != 0;
            if (menu_method == HUNT_WILD && ally) continue;
            const u32 key = hunt_key(menu_method, row.pokemon & 1023u, row.pokemon >> 10);
            char label[32];
            if (!matches_name(hunt_name(key, label), search_query)) continue;
            const u16 caller = row.caller == row.pokemon ? 0 : row.caller;
            const u8 occurrence = ally ? LOCATION_ALLY : LOCATION_WILD;
            unsigned existing = 0;
            while (existing < search_count &&
                   (search_matches[existing] != key || search_callers[existing] != caller))
                ++existing;
            if (existing < search_count) {
                search_occurrences[existing] |= occurrence;
                continue;
            }
            if (key == preferred && !caller) draft_target = search_count;
            search_callers[search_count] = caller;
            search_occurrences[search_count] = occurrence;
            search_matches[search_count++] = key;
        }
        return;
    }
    const unsigned count = hunt_list_count(menu_method);
    const bool warp = menu_method == HUNT_LEGEND || menu_method == HUNT_BEAST;
    for (unsigned i = 0; i < count; ++i) {
        char label[32];
        const u32 key = warp ? hunt_warp_list_key(menu_method, i) : hunt_list_key(menu_method, i);
        if (menu_method == HUNT_GIFT &&
            gift_is_starter(key) != (target_submenu == STATIC_STARTER)) continue;
        if (!key || !matches_name(hunt_name(key, label), search_query)) continue;
        if (key == preferred) draft_target = search_count;
        search_matches[search_count++] = key;
    }
    if (warp) {
        for (unsigned i = 1; i < search_count; ++i) {
            const u32 key = search_matches[i];
            char name_buffer[32], previous[32];
            const char *name = hunt_name(key, name_buffer);
            unsigned pos = i;
            while (pos && strcmp(hunt_name(search_matches[pos - 1], previous), name) > 0) {
                search_matches[pos] = search_matches[pos - 1];
                --pos;
            }
            search_matches[pos] = key;
        }
        draft_target = 0;
        for (unsigned i = 0; i < search_count; ++i)
            if (search_matches[i] == preferred) { draft_target = i; break; }
    }
    if (!table_target_selection()) refresh_search_hints();
}

static u32 sample_field_zone(void)
{
    const u32 zone = read_current_zone();
    if (zone != UNKNOWN_ZONE) {
        atomic_store(&last_field_zone, zone);
        atomic_store(&last_field_tick, (u32)svcGetSystemTick());
    } else if ((u32)svcGetSystemTick() - atomic_load(&last_field_tick) >= 536246960u) {
        atomic_store(&last_field_zone, UNKNOWN_ZONE);
    }
    return zone;
}

static void capture_battle_zone(void)
{
    u32 zone = sample_field_zone();
    // Field structures may already be gone when the enemy party is created.
    if (zone == UNKNOWN_ZONE && (u32)svcGetSystemTick() - atomic_load(&last_field_tick) < 536246960u)
        zone = atomic_load(&last_field_zone);
    atomic_store(&battle_zone, zone);
    atomic_store(&last_field_zone, UNKNOWN_ZONE);
}

static u32 captured_zone(bool gift)
{
    const u32 zone = gift ? sample_field_zone() : atomic_load(&battle_zone);
    return zone == UNKNOWN_ZONE ? 0 : zone + 1;
}

static void refresh_current_zone(void)
{
    const u32 zone = counter_battle_active() ? atomic_load(&battle_zone) : sample_field_zone();
    if (zone == current_zone) return;
    current_zone = zone;
    if (choosing_target && choosing_species && choosing_local) {
        const u32 preferred = search_count ? search_matches[draft_target] : counter_target();
        refresh_targets(preferred);
    }
}

static void open_species(bool local)
{
    choosing_local = local;
    search_query[0] = 0;
    const u32 active = counter_target();
    const u32 preferred = menu_method == HUNT_GIFT && hunt_method(active) != HUNT_GIFT
        ? gift_choice : active;
    refresh_targets(preferred);
    choosing_species = true;
}

enum KeyboardKey { LETTER_UMLAUT_U = 1, LETTER_UMLAUT_A, LETTER_ESZETT, KEY_ERASE, KEY_CLEAR };
struct KeyRow { unsigned x, y; const char *keys; };
static const struct KeyRow keyboard_rows[] = {
    {267, 41, "\003"},
    {14, 69, "QWERTZUIOP\001"},
    {25, 97, "ASDFGHJKL \002"},
    {48, 125, "YXCVBNM"},
    {99, 153, "\004\005"}
};

#define KEY_WIDTH 26u
#define KEY_HEIGHT 25u

static bool identity_available, gender_getter_available;
static void start_hunt(u32 target, bool ask);

static bool target_selectable(void)
{
    if (!choosing_local && location_method())
        return draft_target < manual_count && manual_results[draft_target].selectable;
    return draft_target < search_count && ((menu_method != HUNT_LEGEND && menu_method != HUNT_BEAST) ||
           hunt_warp_available(search_matches[draft_target]));
}

static void accept_target(void)
{
    if (!target_selectable()) return;
    u32 key;
    if (!choosing_local && location_method()) {
        const u16 id = manual_results[draft_target].id;
        key = hunt_key(menu_method, id & 1023u, id >> 10);
    } else key = search_matches[draft_target];
    if ((identity_available || gender_getter_available) && hunt_gender_choice(key)) {
        gender_target = key;
        gender_choice = GENDER_UNKNOWN;
        choosing_gender = true;
    } else start_hunt(key, true);
}

static void accept_name(void)
{
    const bool exporting = archive_action == ARCHIVE_NAME;
    const bool ok = exporting ? export_hunt_report(file_name, exported_name) : archive_device_set(file_name);
    archive_export_status = ok ? 1 : -1;
    if (ok) archive_action = ARCHIVE_ACTIONS;
}

static void keyboard_touch(unsigned x, unsigned y)
{
    if (congratulations_active()) return;
    const bool archive_search = archive_search_open();
    const bool naming = name_editing();
    const bool force = shown && confirming_force;
    if (shown && viewing_archive && archive_action == ARCHIVE_BROWSE) {
        if (x >= 75 && x < 245 && y >= 5 && y < 31) {
            const u32 preferred = archive_matches && (!archive_both || !archive_read_only) ? archive_index : 0;
            archive_both = !archive_both;
            refresh_archive(preferred);
            return;
        }
        if (!archive_search && x >= 10 && x < 310 && y >= 40 && y < 72) {
            change_device_filter(x < 50);
            return;
        }
        if (!archive_search && x >= 75 && x < 245 && y >= 100 && y < 126) {
            reset_archive_filters();
            refresh_archive(0);
            return;
        }
        if (!archive_search && archive_query[0] && x >= 10 && x < 173 && y >= 129 && y < 157) {
            archive_query[0] = 0;
            refresh_archive(0);
            return;
        }
    }
    if (!force && !naming && !archive_search && (!shown || !choosing_target || !choosing_species || choosing_local ||
                             choosing_gender || table_target_selection())) return;
    if (y >= 153 && y < 178 && x >= 218 && x < 300) {
        if (force) {
            if (!strcmp(force_input, force_phrase)) {
                toggle_forced_shiny();
                confirming_force = false;
            }
        } else if (naming) accept_name();
        else if (archive_search) archive_keyboard_visible = false;
        else accept_target();
        return;
    }
    char *query = force ? force_input : naming ? file_name : archive_search ? archive_query : search_query;
    unsigned key = 0;
    if ((force || naming) && y >= 153 && y < 178 && x >= 14 && x < 94) key = ' ';
    if (naming && y >= 41 && y < 66 && x >= 14 && x < 264) key = "1234567890"[(x-14)/25];
    for (unsigned r = 0; r < sizeof keyboard_rows / sizeof keyboard_rows[0]; ++r) {
        const struct KeyRow *row = &keyboard_rows[r];
        if (y < row->y || y >= row->y + KEY_HEIGHT || x < row->x) continue;
        for (unsigned i = 0; row->keys[i]; ++i) {
            const unsigned left = row->x + i * KEY_WIDTH;
            if (x >= left && x < left + KEY_WIDTH - 1) key = row->keys[i];
        }
    }

    unsigned n = 0;
    while (query[n]) ++n;
    const unsigned limit = force ? sizeof force_input : naming ? sizeof file_name : SEARCH_SIZE;
    if (((key >= 'A' && key <= 'Z') || (naming && key >= '0' && key <= '9') ||
         ((force || naming) && key == ' ')) && n + 1 < limit) {
        query[n++] = key;
    } else if (!force && !naming && key >= LETTER_UMLAUT_U && key <= LETTER_ESZETT && n + 2 < SEARCH_SIZE) {
        query[n++] = key == LETTER_UMLAUT_U ? 'U' : key == LETTER_UMLAUT_A ? 'A' : 'S';
        query[n++] = key == LETTER_ESZETT ? 'S' : 'E';
    } else if (key == KEY_ERASE && n) {
        --n;
    } else if (key == KEY_CLEAR) {
        n = 0;
    } else {
        return;
    }
    query[n] = 0;
    if (force) return;
    if (naming) { archive_export_status = 0; return; }
    if (archive_search) refresh_archive(0);
    else refresh_targets(0);
}

static bool input_hook_available;
static bool wait_for_release;
static u32 draft_counter;
static bool forced_shiny;
static volatile u32 *shiny_branch;

#define SHINY_BRANCH_ADDRESS 0x003205ccu
#define SHINY_BRANCH_ORIGINAL 0x0a00001cu
#define SHINY_BRANCH_FORCED 0xea00001cu

static void toggle_forced_shiny(void)
{
    if (!shiny_branch) return;
    const u32 expected = forced_shiny ? SHINY_BRANCH_FORCED : SHINY_BRANCH_ORIGINAL;
    if (*shiny_branch != expected) {
        shiny_branch = NULL;
        return;
    }
    *shiny_branch = forced_shiny ? SHINY_BRANCH_ORIGINAL : SHINY_BRANCH_FORCED;
    __asm__ volatile ("mcr p15, 0, %0, c7, c10, 4" : : "r"(0) : "memory");
    invalidate_instruction_cache();
    forced_shiny = !forced_shiny;
}
static bool encounter_counter_available;

#define WILD_PARTY_READY 0x003988b0u
#define PK_ACCESSOR EDITION_ADDRESS(0x004ad590u, 0x004ad588u)
#define SOS_LOTTERY EDITION_ADDRESS(0x003a7e24u, 0x003a7e20u)
#define GIFT_PLACE EDITION_ADDRESS(0x0043ece4u, 0x0043ece0u)
#define MOVIE_AUDIO EDITION_ADDRESS(0x005444bcu, 0x005444b4u)
#define GET_SPECIES EDITION_ADDRESS(0x004af640u, 0x004af638u)
#define GET_FORM EDITION_ADDRESS(0x004adf6cu, 0x004adf64u)
#define GET_GENDER EDITION_ADDRESS(0x004adcb8u, 0x004adcb0u)

#define IS_SHINY 0x003232d0u

static struct EncounterIdentity encounter_identity(const void *pokemon, u32 species, u32 form)
{
    struct EncounterIdentity result = {.species = species, .form = form};
    if (!pokemon || !species || species > HUNT_SPECIES_MAX) return result;
    // The local ExeFS of both editions contains this CoreParam getter.
    // It extracts bits 1..2 of byte 0x15 from the decrypted PK7 block.
    if (gender_getter_available) {
        const u32 gender = ((u32 (*)(const void *))GET_GENDER)(pokemon);
        if (gender <= 2) result.gender = gender + 1;
    }
    if (!identity_available) return result;
    void *accessor = *(void *const *)((const u8 *)pokemon + 12);
    if (!accessor) return result;
    const u32 *raw = *(const u32 *const *)((const u8 *)accessor + 8);
    if (!raw) return result;
    ((void (*)(void *))0x0032258cu)(accessor);
    const u8 *block = ((const u8 *(*)(void *, u32))PK_ACCESSOR)(accessor, 0);
    if (block) {
        const unsigned gender = (block[0x15] >> 1) & 3u;
        result.ec = raw[0];
        result.pid = (u32)block[0x10] | ((u32)block[0x11] << 8) |
                     ((u32)block[0x12] << 16) | ((u32)block[0x13] << 24);
        if (gender <= 2 && !result.gender) result.gender = gender + 1;
        result.identity_known = true;
    }
    ((void (*)(void *))0x00322514u)(accessor);
    return result;
}

static bool same_enemy(const struct EncounterIdentity *a, const struct EncounterIdentity *b)
{
    return a->identity_known && b->identity_known && a->gender && b->gender && a->ec == b->ec && a->pid == b->pid &&
        a->species == b->species && a->form == b->form && a->gender == b->gender;
}

static void observe_phase(const struct EncounterIdentity *mon)
{
    const u32 active = counter_target();
    const enum HuntMethod method = hunt_method(active);
    if (!mon->identity_known || !mon->gender || !active || (method != HUNT_WILD && method != HUNT_SOS) ||
        (method == HUNT_WILD && mon->role == ROLE_FIRST && !battle_field_dynamic) ||
        (method == HUNT_WILD && mon->role == ROLE_HELPER) ||
        (method == HUNT_SOS && mon->role != ROLE_HELPER) ||
        hunt_matches(active, mon->species, mon->form, mon->gender)) return;
    LightLock_Lock(&phase_lock);
    const unsigned size = sizeof phase_candidates / sizeof phase_candidates[0];
    const unsigned used = phase_candidate_count < size ? phase_candidate_count : size;
    for (unsigned i = 0; i < used; ++i) {
        if (same_enemy(&phase_candidates[i].mon, mon)) {
            LightLock_Unlock(&phase_lock);
            return;
        }
    }
    const u32 phase = counter_add_phase(active);
    if (phase) {
        const unsigned i = phase_candidate_count++ % size;
        phase_candidates[i].mon = *mon;
        phase_candidates[i].owner = active;
        phase_candidates[i].find = (struct ShinyFind){
             .target = hunt_key(method, mon->species, mon->form), .encounters = counter_get(),
            .gender = mon->gender, .phase = phase, .has_multi = counter_has_multi(), .multi = counter_multi()
        };
    }
    LightLock_Unlock(&phase_lock);
}

// The caller holds phase_lock.
static enum OpponentRole observed_role(const struct EncounterIdentity *mon)
{
    if (same_enemy(&sole_opponent, mon)) return sole_opponent.role;
    const unsigned size = sizeof battle_opponents / sizeof battle_opponents[0];
    const unsigned used = battle_opponent_count < size ? battle_opponent_count : size;
    for (unsigned i = 0; i < used; ++i)
        if (same_enemy(&battle_opponents[i], mon)) return battle_opponents[i].role;
    return ROLE_UNKNOWN;
}

// Called with phase_lock held, after the capture is attributed to one opponent.
static void offer_extra_find(const struct EncounterIdentity *mon)
{
    if (!input_hook_available || atomic_load(&extra_prompt)) return;
    struct ShinyFind find = {0};
    const unsigned size = sizeof phase_candidates / sizeof phase_candidates[0];
    const unsigned used = phase_candidate_count < size ? phase_candidate_count : size;
    for (unsigned i = 0; i < used; ++i) {
        if (!same_enemy(&phase_candidates[i].mon, mon)) continue;
        find = phase_candidates[i].find;
        if (phase_candidates[i].owner == counter_target()) {
            find.encounters = counter_get();
            find.has_multi = counter_has_multi();
            find.multi = find.has_multi ? counter_multi() : 0;
        }
        break;
    }
    extra_flags = counter_paused_throw() ? EXTRA_PAUSED : 0;
    if (!find.phase) {
        if (!mon->species || mon->species > HUNT_SPECIES_MAX || mon->form >= 32) return;
        if (mon->role == ROLE_UNKNOWN) extra_flags |= EXTRA_ROLE;
        if (mon->role == ROLE_HELPER)
            find.target = hunt_key(HUNT_SOS, mon->species, mon->form);
        else if (mon->role == ROLE_FIRST && static_encounter)
            find.target = static_encounter;
        else
            find.target = counter_random_key(mon->species, mon->form, captured_zone(false));
        if (!find.target && mon->species == 132) {
            extra_flags |= EXTRA_DITTO;
            find.target = hunt_key(HUNT_WILD, 132, 0);
        }
        find.gender = mon->gender;
        find.random = true;
        if (!archive_random_valid(&find)) return;
    }
    find.balls = counter_balls();
    find.zone = captured_zone(false);
    find.time = osGetTime();
    pending_extra = find;
    extra_save_error = !pending_extra_store(&pending_extra, extra_flags);
    atomic_store(&extra_prompt, true);
}

static bool previous_phase(const struct EncounterIdentity *mon, u32 active)
{
    const unsigned used = phase_candidate_count < COUNT(phase_candidates)
        ? phase_candidate_count : COUNT(phase_candidates);
    for (unsigned i = 0; i < used; ++i)
        if (same_enemy(&phase_candidates[i].mon, mon)) return phase_candidates[i].owner != active;
    return false;
}

static void record_caught_pokemon(const struct EncounterIdentity *mon, bool shiny)
{
    const u32 active = counter_target();
    if (successful_throw || (active && hunt_method(active) == HUNT_GIFT)) {
        // SOS counts only called allies, even if Auto selected the same species
        // after the first opponent appeared.
        const bool match = mon->role != ROLE_UNKNOWN &&
                           !(shiny && successful_throw && previous_phase(mon, active)) &&
                           (!successful_throw || hunt_method(active) != HUNT_GIFT) &&
                           (hunt_method(active) != HUNT_SOS || mon->role == ROLE_HELPER) &&
                           (hunt_method(active) != HUNT_STATIC || battle_target_match) &&
                           (hunt_method(active) != HUNT_WILD || mon->role == ROLE_HELPER || battle_field_dynamic) &&
                           hunt_matches(active, mon->species, mon->form, mon->gender);
        if (match) {
            const bool gift = !successful_throw && hunt_method(active) == HUNT_GIFT;
            counter_confirm_caught_target(active, mon->gender, gift, shiny, captured_zone(gift));
            atomic_store(&captured_gender, mon->gender);
            atomic_store(&captured_gender_target, active);
        } else if (successful_throw && shiny) {
            offer_extra_find(mon);
        }
        successful_throw = false;
        transfer_observed = false;
    }
}
#define PLAY_SOUND_EFFECT EDITION_ADDRESS(0x003bde10u, 0x003bde0cu)
#define EARLY_SPARKLE_KEY 0x000c0034u
#define AP_BELL_KEY 0x0009002du
#define AP_BELL_ID 0x0100061cu
#define POPUP_TICKS 804370440ULL

static u32 active_alerts(void)
{
    return atomic_load_explicit(&shiny_alerts, memory_order_relaxed);
}

static bool toggle_alert(enum ShinyAlert alert)
{
    const u32 before = active_alerts();
    const u32 next = before ^ alert;
    alert_storage_error = !save_shiny_alerts(next);
    if (!alert_storage_error) atomic_store_explicit(&shiny_alerts, next, memory_order_relaxed);
    return ((alert_storage_error ? before : next) & alert) != 0;
}

static void observe_early_shiny(const struct EncounterIdentity *mon)
{
    if (!early_shiny_available || !mon->species || mon->species > HUNT_SPECIES_MAX) return;
    const u32 settings = active_alerts();
    const bool popup = (settings & ALERT_POPUP) != 0;
    const bool sound = (settings & ALERT_SOUND) != 0;
    if ((!popup && !sound && !battle_finish_available) ||
        !mon->shiny) return;
    if (battle_finish_available) atomic_store(&enemy_shiny, true);
    observe_phase(mon);
    if (!popup && !sound) return;
    const u32 key = hunt_key(HUNT_SOS, mon->species, mon->form);
    atomic_store_explicit(&notice_pending, (key << 2) | (popup ? 1u : 0u) | (sound ? 2u : 0u),
                          memory_order_relaxed);
}

static void update_early_shiny(void)
{
    unsigned pending = atomic_load(&ap_sound_pending);
    if (pending && atomic_compare_exchange_strong(&ap_sound_pending, &pending, pending - 1) &&
        (atomic_load(&ap_flags) & 3u) == 3u && location_word(0x005fd360u, 0) == AP_BELL_ID) {
        atomic_store(&ap_playing, true);
        ((void (*)(u32, u32, s32, u32))PLAY_SOUND_EFFECT)(AP_BELL_KEY, 0, -1, 0);
        atomic_store(&ap_playing, false);
    }
    const u32 notice = atomic_exchange_explicit(&notice_pending, 0, memory_order_relaxed);
    if (notice & 1u) {
        popup_key = notice >> 2;
        popup_deadline = svcGetSystemTick() + POPUP_TICKS;
    }
    if (notice & 2u)
        ((void (*)(u32, u32, s32, u32))PLAY_SOUND_EFFECT)(EARLY_SPARKLE_KEY, 0, -1, 0);
}

static void clear_pp_observation(void)
{
    LightLock_Lock(&pp_lock);
    pp_context_ready = false;
    pp_hook_checked = false;
    memset(pp_actor, 0, sizeof pp_actor);
    memset(pp_warned, 0, sizeof pp_warned);
    memset(pp_seen, 0, sizeof pp_seen);
    memset(pp_seen_id, 0, sizeof pp_seen_id);
    ap_head = 0;
    atomic_store(&ap_warnings, 0);
    atomic_store(&ap_sound_pending, 0);
    LightLock_Unlock(&pp_lock);
}

void count_wild_party(const void *party)
{
    if (!party) return;
    const unsigned opponents = ((const u8 *)party)[0x18];
    if (!opponents || opponents > 6) return;
    const void *pokemon = *(const void *const *)party;
    if (!pokemon) return;

    atomic_store(&struggle_warnings, 0);
    clear_pp_observation();
    atomic_store(&capture_command_state, 0);
    atomic_store(&enemy_shiny, false);
    atomic_store(&confirming_reset, false);
    capture_battle_zone();
    counter_begin_battle();
    const u32 species = ((u32 (*)(const void *))GET_SPECIES)(pokemon);
    const u32 form = ((u32 (*)(const void *))GET_FORM)(pokemon);
    struct EncounterIdentity mon = encounter_identity(pokemon, species, form);
    mon.role = ROLE_FIRST;
    LightLock_Lock(&phase_lock);
    mon.shiny = early_shiny_available && ((bool (*)(const void *))IS_SHINY)(pokemon);
    sole_opponent = mon;
    sole_opponent_shiny = mon.shiny;
    unambiguous_opponent = opponents == 1;
    phase_candidate_count = 0;
    battle_opponent_count = 0;
    transfer_observed = false;
    successful_throw = false;
    atomic_store(&captured_gender, GENDER_UNKNOWN);
    LightLock_Unlock(&phase_lock);
    const u32 zone = captured_zone(false);
    const u32 field = counter_random_key(species, form, zone);
    static_encounter = hunt_method(field) == HUNT_STATIC ? field : 0;
    battle_field_dynamic = hunt_method(field) == HUNT_WILD;
    const u32 active = counter_target();
    choosing_static = !field && species == 132 && input_hook_available &&
                      hunt_method(active) == HUNT_STATIC && (active & 1023u) == 132;
    battle_target_match = static_encounter && (active & 0x3ffffu) == static_encounter;
    counter_observe_field(species, form, mon.gender, zone, opponents);
    observe_early_shiny(&mon);
}

// Battle.cro calls ITEM_GetBallID while constructing the capture-animation
// sequence. Unlike the inventory callback, this starts after the throw is resolved.
static bool ball_hook_available;
void observe_capture_animation(u32 ball_id, u32 return_address, u32 caught, u32 state_address)
{
    if (!ball_id || (return_address & 3u)) return;
    if (return_address < 12 || !readable_location(return_address - 12) || !readable_location(return_address + 8)) return;
    const volatile u32 *caller = (const volatile u32 *)return_address;
    if (caller[-3] == 0xe1a00008u && caller[-2] == 0xe584a218u &&
        caller[-1] == 0xebff1afau && caller[0] == 0xe3500000u &&
        caller[1] == 0xe5840220u) {
        atomic_store(&capture_command_state, state_address);
        if (counter_ball_thrown(caught == 1) && caught == 1) {
            LightLock_Lock(&phase_lock);
            successful_throw = true;
            // With a single opponent and no SOS additions, the successful
            // capture animation identifies the opponent without a transfer hook.
            if (transfer_observed) record_caught_pokemon(&transferred_opponent, transferred_shiny);
            else if (unambiguous_opponent) {
                record_caught_pokemon(&sole_opponent, sole_opponent_shiny);
                if (!sole_opponent.gender && !atomic_load(&extra_prompt)) successful_throw = true;
            }
            LightLock_Unlock(&phase_lock);
        }
    }
}

void finish_battle_observation(void)
{
    clear_pp_observation();
    atomic_store(&capture_command_state, 0);
    atomic_store(&enemy_shiny, false);
    atomic_store(&confirming_reset, false);
    atomic_store(&battle_zone, UNKNOWN_ZONE);
    atomic_store(&last_field_zone, UNKNOWN_ZONE);
    counter_finish_battle();
    sample_field_zone();
}

// Battle.cro uses four 14-byte records. The move selector reads the current
// move at +6 and its PP at +8 (actor+0x204 for slot zero). The original
// move at +0 and PP at +2 can remain different after a move replacement.
static unsigned remaining_pp(const u8 *actor)
{
    unsigned base = 0, active = 0;
    bool has_active = false;
    for (unsigned i = 0; i < 4; ++i) {
        const u8 *move = actor + 0x1fc + i * 14;
        if (move[0] || move[1]) base += move[2];
        if (move[6] || move[7]) {
            has_active = true;
            active += move[8];
        }
    }
    return has_active ? active : base;
}

// The original opponent and helpers were identified on arrival. Match the
// actor's encryption constant to these snapshots, not to the selected target.
// Neither a previous caller nor the most recent helper is assumed to be the
// one whose PP was depleted. Keep the display data after the actor disappears.
static struct ApWarning make_ap_warning(unsigned slot, u32 identity)
{
    struct ApWarning warning = {.slot = slot, .identity = identity};
    LightLock_Lock(&phase_lock);
    const unsigned size = sizeof battle_opponents / sizeof battle_opponents[0];
    const unsigned used = battle_opponent_count < size ? battle_opponent_count : size;
    if (used) {
        const struct EncounterIdentity *match = NULL;
        const struct EncounterIdentity *last = &battle_opponents[(battle_opponent_count - 1) % size];
        if (sole_opponent.identity_known && sole_opponent.ec == identity) match = &sole_opponent;
        for (unsigned i = 0; i < used; ++i) {
            const struct EncounterIdentity *mon = &battle_opponents[i];
            if (mon->identity_known && mon->ec == identity) {
                if (match && (match->species != mon->species || match->form != mon->form)) {
                    match = NULL;
                    break;
                }
                match = mon;
            }
        }
        if (match && match->species && match->species <= HUNT_SPECIES_MAX && match->form < 64) {
            warning.key = hunt_key(HUNT_SOS, match->species, match->form);
            // The first caller and first helper can be identical even before
            // the helper's first attack. For later helpers compare known slots.
            if (used == 1 && sole_opponent.species == last->species && sole_opponent.form == last->form)
                warning.same_kind = true;
            for (unsigned i = 0; i < 20 && !warning.same_kind; ++i) {
                if (i == slot || !pp_actor[i] || pp_seen_id[i] == identity) continue;
                if (sole_opponent.identity_known && pp_seen_id[i] == sole_opponent.ec &&
                    sole_opponent.species == match->species && sole_opponent.form == match->form)
                    warning.same_kind = true;
                for (unsigned j = 0; j < used && !warning.same_kind; ++j) {
                    const struct EncounterIdentity *other = &battle_opponents[j];
                    if (other->identity_known && other->ec == pp_seen_id[i] &&
                        other->species == match->species && other->form == match->form)
                        warning.same_kind = true;
                }
            }
        }
    }
    LightLock_Unlock(&phase_lock);
    return warning;
}

static void check_enemy_pp(const u8 *actor, unsigned slot, u32 flags)
{
    const unsigned total = remaining_pp(actor);
    const void *core = *(const void *const *)actor;
    u32 identity = 0;
    bool identified = false;
    if (core && readable_location((u32)core + 12)) {
        const void *accessor = *(const void *const *)((const u8 *)core + 12);
        if (accessor && readable_location((u32)accessor + 8)) {
            const u32 *raw = *(const u32 *const *)((const u8 *)accessor + 8);
            if (raw && readable_location((u32)raw)) {
                identity = raw[0];
                identified = true;
            }
        }
    }
    if (pp_seen[slot] != core || pp_seen_id[slot] != identity) {
        pp_seen[slot] = core;
        pp_seen_id[slot] = identity;
        pp_warned[slot] = false;
    }
    if (total != 1) {
        pp_warned[slot] = false;
        return;
    }
    if ((flags & 1u) && !pp_warned[slot]) {
        const unsigned capacity = sizeof ap_queue / sizeof ap_queue[0];
        const unsigned count = atomic_load(&ap_warnings);
        if (count == capacity) return;
        pp_warned[slot] = true;
        struct ApWarning warning = {.slot = slot};
        if (identified) warning = make_ap_warning(slot, identity);
        ap_queue[(ap_head + count) % capacity] = warning;
        atomic_fetch_add(&ap_warnings, 1);
        if (flags & 2u) atomic_fetch_add(&ap_sound_pending, 1);
    }
}

static bool valid_pp_actor(const u8 *actor)
{
    return actor && readable_location((u32)actor) && readable_location((u32)actor + 0x234)
        && actor[0x19] < 20;
}

// Both game routines are observed after they have finished updating the actor.
void observe_pp_actor(const u8 *actor)
{
    if (!(atomic_load(&ap_flags) & 1u) || !valid_pp_actor(actor)) return;
    LightLock_Lock(&pp_lock);
    if (pp_context_ready && readable_location(pp_module + 0x8b564u)) {
        const unsigned slot = actor[0x19];
        const u32 side = ((u32 (*)(u32))(pp_module + 0x8b564u))(slot);
        if (side != pp_player_side) {
            pp_actor[slot] = actor;
            check_enemy_pp(actor, slot, atomic_load(&ap_flags));
        }
    }
    LightLock_Unlock(&pp_lock);
}

static bool install_pp_hook(u32 module, unsigned path)
{
    const u32 address = module + (path == 0 ? 0x29524u : 0x90974u);
    const volatile u32 *code = (const volatile u32 *)address;
    const u32 hook = path == 0 ? (u32)pp_consume_hook : (u32)active_pp_consume_hook;
    u32 *resume = path == 0 ? &resume_pp_consume : &resume_active_pp_consume;
    if (!readable_location(address) || !readable_location(address + 0x60u))
        return false;
    if (path == 0 ? (code[2] != 0xe5d3c208u || code[10] != 0xe5c321feu)
                  : (code[2] != 0xe5d00238u || code[18] != 0xe5c01204u ||
                     code[24] != 0xe5c021feu)) return false;
    if (code[0] == 0xe51ff004u && code[1] == hook)
        return *resume == address + 8;
    const u32 first = path == 0 ? 0xe0613181u : 0xe92d4070u;
    const u32 second = path == 0 ? 0xe0803083u : 0xe1a04000u;
    if (code[0] != first || code[1] != second) return false;
    volatile u32 *patch = writable_code(address, first, second);
    if (!patch) return false;
    *resume = address + 8;
    patch[1] = hook;
    patch[0] = 0xe51ff004u;
    // The write uses Luma's physical alias, not a game virtual address.
    flush_code_range(patch, 8);
    invalidate_instruction_cache();
    return code[0] == 0xe51ff004u && code[1] == hook;
}

// A callback from one path must never disable sampling for the other path,
// or for a second SOS opponent. Only use actors identified by the game.
static void poll_enemy_pp(void)
{
    if (!pp_context_ready || !(atomic_load(&ap_flags) & 1u)) return;
    LightLock_Lock(&pp_lock);
    if (pp_context_ready) {
        const u32 flags = atomic_load(&ap_flags);
        for (unsigned slot = 0; slot < 20; ++slot) {
            const u8 *actor = pp_actor[slot];
            if (!actor) continue;
            if (!valid_pp_actor(actor) || actor[0x19] != slot ||
                *(const void *const *)actor != pp_seen[slot]) {
                pp_actor[slot] = NULL;
                continue;
            }
            check_enemy_pp(actor, slot, flags);
        }
    }
    LightLock_Unlock(&pp_lock);
}

void observe_move_category(u32 move, u32 return_address, const u8 *battle, const u8 *actor)
{
    if ((return_address & 3u) || !battle || !actor) return;
    if (return_address < 12 || !readable_location(return_address - 12) || !readable_location(return_address + 8)) return;
    const volatile u32 *caller = (const volatile u32 *)return_address;
    if (caller[-3] != 0xe1a0000au || caller[-2] != 0xe58da020u ||
        caller[-1] != 0xebfdec56u || caller[0] != 0xe58d0040u ||
        caller[1] != 0xe1a00006u || caller[2] != 0xe5d00019u) return;
    const u32 module = return_address - 0x85274u;
    const volatile u32 *side_code = (const volatile u32 *)(module + 0x8b564u);
    if (!readable_location((u32)side_code) || side_code[0] != 0xe92d41f0u ||
        side_code[1] != 0xe1a06000u) return;
    const u8 *battle_info = *(const u8 *const *)(battle + 4);
    if (!battle_info || !readable_location((u32)battle_info + 0xa80u) ||
        !valid_pp_actor(actor)) return;
    const u32 side = ((u32 (*)(u32))side_code)(actor[0x19]);
    if (atomic_load(&struggle_enabled) && move == 165 && side != battle_info[0xa82])
        atomic_fetch_add(&struggle_warnings, 1);
    // Arm the PP observer on battle setup even if the warning is enabled later.
    LightLock_Lock(&pp_lock);
    if (!pp_hook_checked || pp_module != module) {
        pp_module = module;
        install_pp_hook(module, 0);
        install_pp_hook(module, 1);
        pp_hook_checked = true;
    }
    pp_player_side = battle_info[0xa82];
    pp_context_ready = true;
    const u32 flags = atomic_load(&ap_flags);
    if (side != pp_player_side) {
        const unsigned slot = actor[0x19];
        pp_actor[slot] = actor;
        check_enemy_pp(actor, slot, flags);
    }
    LightLock_Unlock(&pp_lock);
}

static bool capture_absorption_phase(void)
{
    const u32 address = atomic_load(&capture_command_state);
    if (!address || (address & 3u)) return false;
    MemInfo memory;
    PageInfo page;
    if (R_FAILED(svcQueryMemory(&memory, &page, address)) || !(memory.perm & MEMPERM_READ))
        return false;
    // The hardware trace identifies phase 1 as the source of the duplicate sparkle sound.
    return *(const volatile u32 *)address == 1;
}

static bool audio_available;
static bool music_available;

struct MusicVolume {
    void *owner;
    u32 player;
    float volume;
    bool saved;
};

static struct MusicVolume music_volume[2];

#define MUSIC_PLAYER_KEYS 0x006a53b4u
#define AUDIO_MANAGER 0x006915a4u
#define READ_PLAYER_VOLUME EDITION_ADDRESS(0x004b7a90u, 0x004b7a88u)
#define WRITE_PLAYER_VOLUME EDITION_ADDRESS(0x003ba324u, 0x003ba320u)

extern void original_write_player_volume(void *, u32, float);

static atomic_bool shiny_sound_only;
static _Atomic(float) requested_music_volume[2];

void write_player_volume(void *owner, u32 player, float volume)
{
    if (atomic_load_explicit(&shiny_sound_only, memory_order_relaxed)
        && owner && owner == *(void *volatile *)AUDIO_MANAGER) {
        const volatile u32 *players = (const volatile u32 *)MUSIC_PLAYER_KEYS;
        for (unsigned i = 0; i < 2; ++i) {
            if (player == players[i * 6]) {
                if (volume > 0.0f)
                    atomic_store_explicit(&requested_music_volume[i], volume, memory_order_relaxed);
                volume = 0.0f;
                break;
            }
        }
    }
    original_write_player_volume(owner, player, volume);
}

static void update_music(bool muted)
{
    if (!music_available) return;
    void *owner = *(void *volatile *)AUDIO_MANAGER;
    if (!owner || !((void **)owner)[1]) return;
    const volatile u32 *players = (const volatile u32 *)MUSIC_PLAYER_KEYS;
    for (unsigned i = 0; i < 2; ++i) {
        struct MusicVolume *saved = &music_volume[i];
        const u32 player = players[i * 6];
        if (saved->owner != owner || saved->player != player) {
            saved->saved = false;
            saved->owner = owner;
            saved->player = player;
        }
        if (i == 1 && player == players[0]) continue;



        const float requested = atomic_exchange_explicit(
            &requested_music_volume[i], 0.0f, memory_order_relaxed);
        if (requested > 0.0f) {
            saved->volume = requested;
            saved->saved = true;
        }
        if (!muted && !saved->saved) continue;
        const float volume = ((float (*)(void *, u32))READ_PLAYER_VOLUME)(owner, player);
        if (muted && volume > 0.0f) {
            saved->volume = volume;
            saved->saved = true;
            original_write_player_volume(owner, player, 0.0f);
        } else if (!muted && saved->saved) {
            if (volume == 0.0f) original_write_player_volume(owner, player, saved->volume);
            saved->saved = false;
        }
    }
}


#define SOUND_ARCHIVE_SHINY_ID 0x01000238u
#define SOUND_START_REJECTED 1

extern int original_start_sound(void *, void **, u32, void *);

int start_sound(void *player, void **handle, u32 sound_id, void *info)
{
    if (sound_id == SOUND_ARCHIVE_SHINY_ID) {
        if (capture_absorption_phase()) return SOUND_START_REJECTED;
    } else if (!(sound_id == AP_BELL_ID && atomic_load(&ap_playing)) && atomic_load_explicit(&shiny_sound_only, memory_order_relaxed)) {
        return SOUND_START_REJECTED;
    }
    return original_start_sound(player, handle, sound_id, info);
}
static volatile s32 *loader_event;
static volatile s32 *loader_reply;
static Handle loader_arbiter;
static u32 event_stack[1024] __attribute__((aligned(8)));

static void acknowledge_events(void *arg)
{
    enum { LOADER_WAIT = -1, LOADER_OK = 0, LOADER_SLEEP_EXIT = 2,
           LOADER_ABOUT_TO_SWAP = 3, LOADER_ABOUT_TO_EXIT = 4 };
    (void)arg;

    // Luma identifies plugin threads by the first word of their TLS.
    *(volatile u32 *)getThreadLocalStorage() = 0x21545624u;

    for (;;) {
        const s32 event = *loader_event;
        if (event > LOADER_OK) {
            if (event == LOADER_ABOUT_TO_SWAP)
                *loader_event = LOADER_WAIT;
            else if (event <= LOADER_SLEEP_EXIT)
                *loader_event = LOADER_OK;

            *loader_reply = LOADER_OK;
            if (event > LOADER_SLEEP_EXIT)
                svcArbitrateAddressNoTimeout(loader_arbiter, (u32)loader_reply, ARBITRATION_SIGNAL, 1);

            if (event == LOADER_ABOUT_TO_EXIT)
                svcExitThread();
            if (event == LOADER_ABOUT_TO_SWAP) {
                // Luma signals this address after mapping plugin memory back in.
                svcArbitrateAddressNoTimeout(loader_arbiter, (u32)loader_event,
                                             ARBITRATION_WAIT_IF_LESS_THAN, LOADER_OK);
                continue;
            }
        }
        svcSleepThread(250000000);
    }
}

static void setup_loader_events(void)
{
    Handle loader;
    if (R_FAILED(svcConnectToPort(&loader, "plg:ldr"))) return;
    u32 *command = getThreadCommandBuffer();
    command[0] = 9u << 16;
    Result result = svcSendSyncRequest(loader);
    if (R_SUCCEEDED(result) && R_SUCCEEDED((Result)command[1]) && command[3]) {
        volatile u32 *header = (volatile u32 *)PLUGIN_HEADER;
        loader_arbiter = command[3];
        loader_event = (volatile s32 *)header[6];
        loader_reply = (volatile s32 *)header[7];
        if (loader_event && loader_reply) {
            Handle thread;
            if (R_SUCCEEDED(svcCreateThread(&thread, acknowledge_events, 0,
                                            event_stack + 1024, 0x30, -2)))
                svcCloseHandle(thread);
        }
    }
    svcCloseHandle(loader);
}

static void pixel(u8 *base, u32 stride, u32 bpp, u32 x, u32 y, bool ink)
{
    u8 *p = base + x * stride + (239 - y) * bpp;
    for (u32 i = 0; i < bpp; ++i)
        p[i] = ink ? 0xFF : 0;
}

static void line_at(u8 *base, u32 stride, u32 bpp, u32 x, u32 y, const char *text)
{
    for (; *text; ++text, x += FONT_WIDTH) {
        const u8 *glyph = font + (unsigned char)*text * FONT_HEIGHT;
        for (u32 row = 0; row < FONT_HEIGHT; ++row)
            for (u32 col = 0; col < FONT_WIDTH; ++col)
                if (glyph[row] & (0x80u >> col))
                    pixel(base, stride, bpp, x + col, y + row, true);
    }
}

static void line(u8 *base, u32 stride, u32 bpp, u32 y, const char *text)
{
    line_at(base, stride, bpp, 14, y, text);
}

static void draw_count(u8 *base, u32 stride, u32 bpp, u32 y, const char *label, unsigned value)
{
    char text[38];
    unsigned length = 0;
    while (*label) text[length++] = *label++;
    char digits[10];
    unsigned count = 0;
    do {
        digits[count++] = '0' + value % 10;
        value /= 10;
    } while (value);
    while (count) text[length++] = digits[--count];
    text[length] = 0;
    line(base, stride, bpp, y, text);
}

static void menu_row(u8 *base, u32 stride, u32 bpp, u32 y, bool selected, const char *label)
{
    char text[42] = { selected ? '>' : ' ', ' ' };
    unsigned i = 2;
    while (*label && i < sizeof(text) - 1) text[i++] = *label++;
    line(base, stride, bpp, y, text);
}

static bool sos_hunt_selected(void)
{
    return hunt_method(counter_target()) == HUNT_SOS;
}

static u32 editable_counter_value(void)
{
    if (editable_counter == EDIT_MULTI) return counter_multi();
    if (editable_counter == EDIT_BALLS) return counter_balls();
    if (editable_counter == EDIT_PHASES) return counter_phase_count();
    if (editable_counter == EDIT_SOS_CHAIN) return counter_sos_chain();
    return multihunt_settings().enabled ? counter_get() : counter_display_encounters();
}

static u32 counter_step(void)
{
    if (editable_counter == EDIT_BALLS) return 5;
    if (editable_counter == EDIT_SOS_CHAIN || editable_counter == EDIT_PHASES) return 10;
    return 50;
}

static void target_label(char label[43], const char *category, u32 key)
{
    char buffer[32];
    unsigned pos = 0;
    while (*category) label[pos++] = *category++;
    label[pos++] = ':';
    label[pos++] = ' ';
    const char *name = hunt_name(key, buffer);
    while (*name && pos < 42) label[pos++] = *name++;
    label[pos] = 0;
}

static u32 location_heading_extra(void)
{
    const struct LocationZone *zone = location_zone();
    if (!zone) return 0;
    unsigned length = 0;
    while (zone->name[length]) ++length;
    return length >= 20 ? 13 : 0;
}

static void location_heading(u8 *base, u32 stride, u32 bpp, u32 y)
{
    const struct LocationZone *zone = location_zone();
    const char *name = zone ? zone->name : "UNBEKANNT";
    char label[40] = "AKTUELLER STANDORT: ";
    unsigned pos = sizeof "AKTUELLER STANDORT: " - 1;
    if (location_heading_extra()) {
        line(base, stride, bpp, y, "AKTUELLER STANDORT:");
        line(base, stride, bpp, y + 13, name);
        return;
    }
    while (*name) label[pos++] = *name++;
    label[pos] = 0;
    line(base, stride, bpp, y, label);
}

static bool search_target_at_location(u32 key, const struct LocationZone *zone)
{
    const u16 id = key & 0xffffu;
    for (unsigned i = 0; i < zone->count; ++i) {
        const struct LocationEncounter row = ACTIVE_ENCOUNTERS[zone->first + i];
        if (row.pokemon == id && (menu_method == HUNT_SOS || !row.caller)) return true;
    }
    return false;
}

static u32 draw_wrapped_hint(u8 *base, u32 stride, u32 bpp, u32 y, const char *text)
{
    while (*text) {
        char label[43];
        const size_t remaining = strlen(text);
        size_t length = remaining < sizeof label ? remaining : sizeof label - 1;
        if (length < remaining) {
            size_t space = length;
            while (space && text[space] != ' ') --space;
            if (space) length = space;
        }
        memcpy(label, text, length);
        label[length] = 0;
        line(base, stride, bpp, y, label);
        y += 11;
        text += length;
        while (*text == ' ') ++text;
    }
    return y;
}

static void draw_location_absence(u8 *base, u32 stride, u32 bpp, u32 y, const char *location)
{
    char label[96];
    if (!strncmp(location, "ROUTE ", 6) && location[6] >= '0' && location[6] <= '9') {
        const char *number = location + 6;
        int length = 1;
        while (number[length] >= '0' && number[length] <= '9') ++length;
        snprintf(label, sizeof label, "AUF AKTUELLER ROUTE %.*s NICHT VORKOMMEND", length, number);
    } else {
        snprintf(label, sizeof label, "IN %s NICHT VORKOMMEND", location);
    }
    draw_wrapped_hint(base, stride, bpp, y, label);
}

static void draw_search_hint(u8 *base, u32 stride, u32 bpp, u16 key, u32 y, bool selected)
{
    if (search_hint.key != key) search_hint = describe_search_hint(key);
    char label[64], name[32];
    snprintf(label, sizeof label, "HINWEIS: %.30s", hunt_name(key, name));
    menu_row(base, stride, bpp, y, selected, label);
    y += 14;
    if (search_hint.caller) {
        const u32 caller = hunt_key(HUNT_SOS, search_hint.caller & 1023u, search_hint.caller >> 10);
        snprintf(label, sizeof label, "SOS-HELFER VON %s", hunt_name(caller, name));
        y = draw_wrapped_hint(base, stride, bpp, y, label);
    }
    if (!search_hint.categories) {
        if (!location_method()) {
            line(base, stride, bpp, y, "KEINE BEGEGNUNG IM PLUGIN GELISTET");
            return;
        }
        const unsigned species = key & 1023u;
        if (species == 26u || species == 65u)
            line(base, stride, bpp, y, (ultra_sun ? "KOMMT IN ULTRASONNE NICHT WILD VOR" : "KOMMT IN ULTRAMOND NICHT WILD VOR"));
        else
            line(base, stride, bpp, y, "KEINE BEGEGNUNG IM PLUGIN GELISTET");
        y += 11;
        for (unsigned i = 0; i < sizeof evolution_hints / sizeof evolution_hints[0]; ++i) {
            const struct EvolutionHint *evolution = &evolution_hints[i];
            if (evolution->key != key) continue;
            snprintf(label, sizeof label, "ENTWICKLUNG AUS %s", hunt_name(evolution->source, name));
            y = draw_wrapped_hint(base, stride, bpp, y, label);
            draw_wrapped_hint(base, stride, bpp, y, evolution->condition);
            return;
        }
        return;
    }
    line(base, stride, bpp, y, "AUSWAEHLBAR UNTER:");
    for (unsigned method = HUNT_LEGEND; method <= HUNT_BEAST; ++method) {
        if (search_hint.categories & (1u << method)) {
            y += 11;
            line(base, stride, bpp, y, method == HUNT_SOS ? "SOS > MANUELLE ZIELAUSWAHL" :
                 hunt_method_name(method));
        }
    }
}

#define DETAIL_LINES 8u

struct ManualDetails {
    u8 *base;
    u32 stride, bpp;
    unsigned line;
};

static const char *edition_name(unsigned editions)
{
    if (editions == (EDITION_SUN | EDITION_MOON)) return "US UM";
    if (editions == EDITION_SUN) return "US";
    if (editions == EDITION_MOON) return "UM";
    return "EDITION OFFEN";
}

static void manual_detail(struct ManualDetails *details, const char *text)
{
    while (*text) {
        char label[43];
        const size_t remaining = strlen(text);
        size_t length = remaining < sizeof label ? remaining : sizeof label - 1;
        if (length < remaining) {
            size_t space = length;
            while (space && text[space] != ' ') --space;
            if (space) length = space;
        }
        memcpy(label, text, length);
        label[length] = 0;
        const unsigned first = detail_page * DETAIL_LINES;
        if (details->base && details->line >= first && details->line < first + DETAIL_LINES)
            line(details->base, details->stride, details->bpp, 119 + 11 * (details->line - first), label);
        ++details->line;
        text += length;
        while (*text == ' ') ++text;
    }
}

static void manual_location(struct ManualDetails *details, const char *place)
{
    char label[96];
    if (!strncmp(place, "ROUTE ", 6) && place[6] >= '0' && place[6] <= '9') {
        int length = 1;
        while (place[6 + length] >= '0' && place[6 + length] <= '9') ++length;
        snprintf(label, sizeof label, "AUF AKTUELLER ROUTE %.*s NICHT VORKOMMEND", length, place + 6);
    } else {
        snprintf(label, sizeof label, "IN %s NICHT VORKOMMEND", place);
    }
    manual_detail(details, label);
}

static void manual_detail_gap(struct ManualDetails *details)
{
    if (details->line % DETAIL_LINES) ++details->line;
}

static void manual_acquisition(struct ManualDetails *details, const struct Acquisition row)
{
    char label[112], name[32];
    const char *place = acquisition_places[row.place];
    const char *edition = edition_name(row.editions);
    static const char *const kind_names[] = {
        "WILD", "SOS", "ULTRAPFORTE > LEGENDEN", "ULTRAPFORTE > ULTRABESTIEN",
        "STATIC", "GESCHENK", "FUNDORT", "EVENT"
    };
    if (row.kind == ACQUIRE_SOS) {
        char caller[64];
        snprintf(label, sizeof label, "SOS: %s (%s)", place, edition);
        snprintf(caller, sizeof caller, "HELFER VON %s", hunt_name(row.caller, name));
        struct ManualDetails measured = {0};
        manual_detail(&measured, label);
        manual_detail(&measured, caller);
        const unsigned room = DETAIL_LINES - details->line % DETAIL_LINES;
        if (measured.line > room) details->line += room;
        manual_detail(details, label);
        manual_detail(details, caller);
        return;
    } else if (place[0]) {
        snprintf(label, sizeof label, "%s: %s (%s)", kind_names[row.kind], place, edition);
    } else {
        snprintf(label, sizeof label, "%s (%s)", kind_names[row.kind], edition);
    }
    manual_detail(details, label);
}

static const char *location_evolution_note(u16 key)
{
    switch (key) {
    case 462: return "MAGNETON ENTWICKELT SICH BEI EINEM LEVELAUFSTIEG IN EINEM MAGNETFELD: "
                     "AM GLUEHBERG ODER IM CANYON VON PONI.";
    case 476: return "NASGNET ENTWICKELT SICH BEI EINEM LEVELAUFSTIEG IN EINEM MAGNETFELD: "
                     "AM GLUEHBERG ODER IM CANYON VON PONI.";
    case 738: return "AKKUP ENTWICKELT SICH BEI EINEM LEVELAUFSTIEG IN EINEM MAGNETFELD: "
                     "AM GLUEHBERG ODER IM CANYON VON PONI.";
    case 470: return "EVOLI ENTWICKELT SICH BEI EINEM LEVELAUFSTIEG IN DER NAEHE "
                     "DES MOOSFELSENS IM SCHATTENDSCHUNGEL.";
    case 471: return "EVOLI ENTWICKELT SICH BEI EINEM LEVELAUFSTIEG IN DER NAEHE "
                     "DES EISFELSENS IN DER HOEHLE AM MOUNT LANAKILA (ULA-ULA).";
    case 740: return "KRABBOX ENTWICKELT SICH BEI EINEM LEVELAUFSTIEG AM MOUNT LANAKILA. "
                     "DAS GEHT BEREITS AM BERGFUSS BEIM KAPU-DORF AUF ULA-ULA.";
    case 26: case 26 | (1 << 10):
        return "ENTWICKLE PIKACHU MIT EINEM DONNERSTEIN. IM ULTRABEREICH ENTSTEHT "
               "KANTO-RAICHU, IN ALOLA ALOLA-RAICHU.";
    case 103: case 103 | (1 << 10):
        return "ENTWICKLE OWEI MIT EINEM BLATTSTEIN. IM ULTRABEREICH ENTSTEHT "
               "KANTO-KOKOWEI, IN ALOLA ALOLA-KOKOWEI.";
    case 105:
        return "TRAGOSSO ENTWICKELT SICH BEI EINEM LEVELAUFSTIEG AB LEVEL 28 "
               "IM ULTRABEREICH ZU KANTO-KNOGGA.";
    default: return NULL;
    }
}

static void manual_details(u8 *base, u32 stride, u32 bpp, struct ManualResult result)
{
    struct ManualDetails details = {base, stride, bpp, 0};
    char label[112], name[32];
    const u16 id = result.id;
    const struct AcquisitionIndex *entry = find_acquisition(id);
    const unsigned flags = entry ? entry->flags : 0;
    const bool outside = flags & ACQUIRE_OUTSIDE;
    const unsigned editions = flags & (EDITION_SUN | EDITION_MOON);
    const struct LocationZone *zone = location_zone();
    bool wild = false, sos = false, here = false;
    bool other_edition_encounter = false, local_alternative = false, historical = false;
    if (entry) {
        for (unsigned i = 0; i < entry->count; ++i) {
            const struct Acquisition row = acquisition_rows[entry->first + i];
            historical |= row.kind == ACQUIRE_EVENT;
            if (!(row.editions & (ultra_sun ? EDITION_SUN : EDITION_MOON))) {
                other_edition_encounter |= row.kind <= ACQUIRE_STATIC;
                continue;
            }
            local_alternative |= row.kind != ACQUIRE_EVENT &&
                row.kind != ACQUIRE_WILD && row.kind != ACQUIRE_SOS;
            wild |= row.kind == ACQUIRE_WILD;
            sos |= row.kind == ACQUIRE_SOS;
            if (zone && row.kind == (menu_method == HUNT_WILD ? ACQUIRE_WILD : ACQUIRE_SOS) &&
                !strcmp(acquisition_places[row.place], zone->name)) here = true;
        }
    }
    if (zone && result.selectable && !here) {
        manual_location(&details, zone->name);
        manual_detail_gap(&details);
    }
    if (!result.selectable && menu_method == HUNT_WILD && !wild && sos)
        manual_detail(&details, (ultra_sun ? "IN ULTRASONNE ALS SOS-HELFER" : "IN ULTRAMOND ALS SOS-HELFER"));
    if (outside) {
        manual_detail(&details, historical ? "HEUTE PER TAUSCH ODER TRANSFER" :
                      "NUR MIT POKEMON VON AUSSERHALB");
        if (historical) manual_detail(&details, "FRUEHERE VERTEILUNG SIEHE FUNDORT");
    } else if (editions) {
        snprintf(label, sizeof label, "ERHAELTLICH IN: %s", edition_name(editions));
        manual_detail(&details, label);
    } else {
        manual_detail(&details, "BEZUGSWEG NICHT EINDEUTIG BELEGT");
    }
    if (!wild && !sos) {
        if (outside || other_edition_encounter || local_alternative ||
            (entry && editions && !entry->count))
            manual_detail(&details, (ultra_sun ? "KOMMT IN ULTRASONNE NICHT WILD VOR" : "KOMMT IN ULTRAMOND NICHT WILD VOR"));
        else if (editions) manual_detail(&details, (ultra_sun ? "KEIN WILDVORKOMMEN IN US BELEGT" : "KEIN WILDVORKOMMEN IN UM BELEGT"));
    }
    if (entry && entry->count) {
        manual_detail_gap(&details);
        // Put the current method first and retain the other acquisition paths.
        const unsigned primary = menu_method == HUNT_WILD ? ACQUIRE_WILD : ACQUIRE_SOS;
        for (unsigned pass = 0; pass < 2; ++pass)
            for (unsigned i = 0; i < entry->count; ++i) {
                const struct Acquisition row = acquisition_rows[entry->first + i];
                if ((row.kind == primary) == (pass == 0)) manual_acquisition(&details, row);
            }
    }
    for (unsigned i = 0; i < sizeof evolution_hints / sizeof evolution_hints[0]; ++i) {
        const struct EvolutionHint *evolution = &evolution_hints[i];
        if (evolution->key != id) continue;
        const char *location_note = location_evolution_note(id);
        if (location_note) {
            manual_detail(&details, location_note);
        } else {
            snprintf(label, sizeof label, "ENTWICKLUNG AUS %s", hunt_name(evolution->source, name));
            manual_detail(&details, label);
            manual_detail(&details, evolution->condition);
        }
        const unsigned route_editions = evolution_editions[i];
        if (route_editions && (route_editions != (EDITION_SUN | EDITION_MOON) ||
                               route_editions != editions)) {
            snprintf(label, sizeof label, "ENTWICKLUNGSWEG: %s", edition_name(route_editions));
            manual_detail(&details, label);
        } else if (outside) {
            manual_detail(&details, "NACH TRANSFER DER VORSTUFE");
        }
    }
    detail_pages = (details.line + DETAIL_LINES - 1) / DETAIL_LINES;
    if (detail_pages > 1) {
        snprintf(label, sizeof label, "LINKS/RECHTS: DETAILS %u/%u", detail_page + 1, detail_pages);
        line(base, stride, bpp, 212, label);
    } else {
        detail_pages = 1;
    }
}

static void manual_pokemon_menu(u8 *base, u32 stride, u32 bpp)
{
    line(base, stride, bpp, 32, "MANUELLE POKEMON-AUSWAHL");
    if (search_query[0]) {
        char label[32];
        snprintf(label, sizeof label, "SUCHE: %s", search_query);
        line(base, stride, bpp, 48, label);
    } else {
        line(base, stride, bpp, 48, "NAMEN EINGEBEN ODER LISTE BLAETTERN");
    }
    if (!manual_count) {
        line(base, stride, bpp, 70, "KEINE TREFFER");
        line(base, stride, bpp, 225, "B: ZURUECK");
        return;
    }
    const unsigned page_size = 4;
    const unsigned first = draft_target / page_size * page_size;
    for (unsigned i = first; i < manual_count && i < first + page_size; ++i) {
        char label[43], name[32];
        snprintf(label, sizeof label, "%-28.28s %s", hunt_name(manual_results[i].id, name),
                 manual_results[i].selectable ? "WAEHLBAR" : "HINWEIS");
        menu_row(base, stride, bpp, 63 + 13 * (i - first), i == draft_target, label);
    }
    const struct ManualResult result = manual_results[draft_target];
    manual_details(base, stride, bpp, result);
    line(base, stride, bpp, 225, target_error ? (counter_battle_active() ? "FANG LAEUFT ODER SD PRUEFEN" : "SD: ZIEL NICHT GESPEICHERT") :
        result.selectable ? "HOCH/RUNTER  A: WAEHLEN  B: ZURUECK" :
                            "HOCH/RUNTER  B: ZURUECK");
}

static const char *location_choice_name(void)
{
    const struct LocationZone *zone = location_zone();
    if (!zone) return "POKEMON AN DIESEM ORT";
    const char *name = zone->name;
    if (!strncmp(name, "ROUTE ", 6)) return "POKEMON AUF DER ROUTE";
    if (strstr(name, " CITY"))
        return "POKEMON IN DER STADT";
    return "POKEMON AN DIESEM ORT";
}

enum CapPikachuStatus { CAP_UNREADABLE, CAP_SHINY_POSSIBLE, CAP_SHINY_BLOCKED };

// PokeReader's USUM MyStatus address. Validate the loaded trainer block
// before using its ID halves. Neither the IDs nor their derived value are
// displayed or written to SD. Both edition markers are accepted for shared saves.
static enum CapPikachuStatus cap_pikachu_status(void)
{
    const u32 address = 0x33012818u;
    if (!readable_location(address) || !readable_location(address + 0x50u))
        return CAP_UNREADABLE;
    const volatile u8 *status = (const volatile u8 *)address;
    if ((status[4] != 32 && status[4] != 33) || status[5] > 1 ||
        status[0x35] < 1 || status[0x35] > 10 || status[0x35] == 6)
        return CAP_UNREADABLE;
    const u16 first_character = status[0x38] | ((u16)status[0x39] << 8);
    if (!first_character || first_character == 0xffffu) return CAP_UNREADABLE;
    const u32 id = *(const volatile u32 *)address;
    const unsigned tsv = ((id & 0xffffu) ^ (id >> 16)) >> 4;
    return tsv == 1009u ? CAP_SHINY_BLOCKED : CAP_SHINY_POSSIBLE;
}

static void gift_instructions(u8 *base, u32 stride, u32 bpp, u32 key, u32 y)
{
    const u32 variant = key & 0xffffu;
    const char *location;
    switch (variant) {
    case 25u | (GIFT_SURF << 10): location = "KANTAI CITY: SURFER-VEREIN"; break;
    case 25u | (GIFT_PARTNER_CAP << 10): location = "PIKACHU-TAL (QR-CODE)"; break;
    case 133u | (GIFT_EGG << 10): location = "DAS GESCHENK-EI IM POKEMON-HORT ABHOLEN."; break;
    case 772: location = "ALTER PFAD VON PONI / AETHER-PARADIES"; break;
    case 803: location = "ULTRAMEGALOPOLIS: MEGALOTURM"; break;
    case 722: case 725: case 728: location = "ROUTE 1: STARTER"; break;
    case 137: location = "ROUTE 15: AETHER-HAUS"; break;
    case 142: location = "DORF DES SEEFAHRERVOLKES"; break;
    default: return;
    }
    y = draw_wrapped_hint(base, stride, bpp, y, location);
    if (variant == (25u | (GIFT_SURF << 10))) {
        y = draw_wrapped_hint(base, stride, bpp, y,
            "ERST NACH SCHLAGEN ALLER HIGHSCORES AUF ALLEN VIER MANTAX-SURFSTRECKEN VERFUEGBAR.");
    }
    y += 4;
    line(base, stride, bpp, y, "SCHILLERPIN OHNE WIRKUNG.");
    if (variant == (25u | (GIFT_PARTNER_CAP << 10))) {
        const enum CapPikachuStatus result = cap_pikachu_status();
        if (result != CAP_UNREADABLE) {
            y += 15;
            line(base, stride, bpp, y, result == CAP_SHINY_BLOCKED
                 ? "AUF DIESEM SPIELSTAND SHINYLOCKED" : "AUF DIESEM SPIELSTAND SHINYHUNTBAR");
        }
    }
}

static const char *legend_team_hint(u32 key)
{
    switch (key & 1023u) {
    case 384: return "GROUDON UND KYOGRE MUESSEN IM TEAM SEIN.";
    case 645: return "BOREOS UND VOLTOLOS MUESSEN IM TEAM SEIN.";
    case 245: return "RAIKOU UND ENTEI MUESSEN IM TEAM SEIN.";
    case 646: return "RESHIRAM UND ZEKROM MUESSEN IM TEAM SEIN.";
    case 487: return "DIALGA UND PALKIA MUESSEN IM TEAM SEIN.";
    default: return NULL;
    }
}

static void target_page_number(u8 *base, u32 stride, u32 bpp, unsigned count, unsigned page_size)
{
    const unsigned pages = (count + page_size - 1) / page_size;
    if (pages <= 1) return;
    char label[24];
    snprintf(label, sizeof label, "SEITE %u VON %u", draft_target / page_size + 1, pages);
    line_at(base, stride, bpp, 260 - strlen(label) * FONT_WIDTH, 32, label);
}

static void target_selection_table(u8 *base, u32 stride, u32 bpp)
{
    line(base, stride, bpp, 52, "POKEMON");
    const unsigned page_size = menu_method == HUNT_GIFT ? 6 : 8;
    target_page_number(base, stride, bpp, search_count, page_size);
    const bool warp = menu_method == HUNT_LEGEND || menu_method == HUNT_BEAST;
    const unsigned first = draft_target / page_size * page_size;
    for (unsigned i = first; i < search_count && i < first + page_size; ++i) {
        char name[32], label[43];
        const u32 key = search_matches[i];
        const char *pokemon = hunt_name(key, name);
        if (warp && !hunt_warp_available(key))
            snprintf(label, sizeof label, "%s  [NUR %s]", pokemon, ultra_sun ? "UM" : "US");
        else snprintf(label, sizeof label, "%s", pokemon);
        menu_row(base, stride, bpp, 68 + 12 * (i - first), i == draft_target, label);
    }
    if (menu_method == HUNT_GIFT && search_count)
        gift_instructions(base, stride, bpp, search_matches[draft_target], 150);
    if (menu_method == HUNT_LEGEND && search_count) {
        const char *hint = legend_team_hint(search_matches[draft_target]);
        if (hint) line(base, stride, bpp, 172, hint);
    }
    const bool unavailable = warp && search_count && !hunt_warp_available(search_matches[draft_target]);
    if (unavailable)
        line(base, stride, bpp, 172, ultra_sun ? "NUR IN ULTRA MOND VERFUEGBAR" : "NUR IN ULTRA SONNE VERFUEGBAR");
    line(base, stride, bpp, 212, unavailable ? "HOCH/RUNTER: WAHL  B: ZURUECK" : "HOCH/RUNTER: WAHL  A: OK  B: ZURUECK");
    if (target_error) line(base, stride, bpp, 225, counter_battle_active() ? "FANG LAEUFT ODER SD PRUEFEN" : "SD: ZIEL NICHT GESPEICHERT");
}

static void location_table(u8 *base, u32 stride, u32 bpp)
{
    if (!search_count) {
        line(base, stride, bpp, 87, !location_zone() ? "STANDORT NICHT ERKANNT" :
             "KEINE PASSENDEN POKEMON AN DIESEM ORT");
        return;
    }
    const unsigned page_size = menu_method == HUNT_SOS ? 5 : 8;
    target_page_number(base, stride, bpp, search_count, page_size);
    const unsigned first = draft_target / page_size * page_size;
    line(base, stride, bpp, 84, "POKEMON");
    if (menu_method == HUNT_SOS) line(base + 146 * stride, stride, bpp, 84, "VORKOMMEN");
    u32 y = 100;
    for (unsigned i = first; i < search_count && i < first + page_size; ++i) {
        char name[32];
        menu_row(base, stride, bpp, y, i == draft_target, hunt_name(search_matches[i], name));
        y += 12;
        if (menu_method != HUNT_SOS) continue;
        const u16 caller = search_callers[i];
        if (!caller) {
            const u8 occurrence = search_occurrences[i];
            line(base + 146 * stride, stride, bpp, y - 12, occurrence == LOCATION_WILD ? "WILD" :
                 occurrence == LOCATION_ALLY ? "SOS-HELFER" : "WILD / HELFER");
        }
        else {
            char label[43] = "  QUEREINSTEIGER VON ";
            unsigned pos = sizeof "  QUEREINSTEIGER VON " - 1;
            const char *text = hunt_name(hunt_key(HUNT_SOS, caller & 1023, caller >> 10), name);
            while (*text && pos < sizeof label - 1) label[pos++] = *text++;
            label[pos] = 0;
            line(base, stride, bpp, y, label);
            y += 10;
        }
    }
}

// Read the same MCU percentage register used by Luma3DS Rosalina.
static int battery_percent = -1;
static u64 next_battery_refresh;

static void refresh_battery(void)
{
    const u64 now = svcGetSystemTick();
    if (now < next_battery_refresh) return;
    next_battery_refresh = now + 1341232400ULL; // five seconds
    battery_percent = -1;

    Handle handle = 0;
    bool registered = false;
    if (*srvGetSessionHandle() && R_SUCCEEDED(srvIsServiceRegistered(&registered, "mcu::HWC")) && registered) {
        // SRV GetServiceHandle with flag 1: do not wait for a free session.
        // Set the flag explicitly because the game thread need not use libctru TLS.
        u32 *cmd = getThreadCommandBuffer();
        cmd[0] = IPC_MakeHeader(5, 4, 0);
        memcpy(cmd + 1, "mcu::HWC", 8);
        cmd[3] = 8;
        cmd[4] = 1;
        if (R_SUCCEEDED(svcSendSyncRequest(*srvGetSessionHandle())) && R_SUCCEEDED((Result)cmd[1]))
            handle = cmd[3];
    }
    // Luma's service-session fallback is also used by Rosalina.
    if (!handle && R_FAILED(duplicate_service_session(0, &handle, "mcu::HWC"))) return;
    if (!handle) return;

    u8 percent[2] = {0xff, 0};
    u32 *cmd = getThreadCommandBuffer();
    cmd[0] = IPC_MakeHeader(1, 2, 2);
    cmd[1] = 0x0b;
    cmd[2] = sizeof percent;
    cmd[3] = IPC_Desc_Buffer(sizeof percent, IPC_BUFFER_W);
    cmd[4] = (u32)percent;
    Result result = svcSendSyncRequest(handle);
    if (R_SUCCEEDED(result)) result = (Result)cmd[1];
    svcCloseHandle(handle);
    if (R_SUCCEEDED(result) && percent[0] <= 100)
        battery_percent = percent[0] + (percent[0] < 100 && percent[1] >= 128);
}

static void right_text(u8 *base, u32 stride, u32 bpp, unsigned edge, unsigned y, const char *text)
{
    line_at(base, stride, bpp, edge - strlen(text) * FONT_WIDTH, y, text);
}

static void archive_row(u8 *base, u32 stride, u32 bpp, unsigned y, const char *label, const char *value)
{
    line_at(base, stride, bpp, 26, y, label);
    right_text(base, stride, bpp, 260, y, value);
}

static void archive_number(u8 *base, u32 stride, u32 bpp, unsigned y, const char *label, u32 value)
{
    char digits[14];
    unsigned i = sizeof digits - 1, count = 0;
    digits[i] = 0;
    do {
        if (count && !(count % 3)) digits[--i] = '.';
        digits[--i] = '0' + value % 10;
        value /= 10;
        ++count;
    } while (value);
    archive_row(base, stride, bpp, y, label, digits + i);
}

static bool save_archive_edit(void)
{
    struct ShinyFind edit = visible_find;
    if (archive_option == ARCHIVE_TIME) {
        edit.unknown = (edit.unknown & ~(UNKNOWN_DATE | UNKNOWN_CLOCK)) | time_mask;
        if (!archive_set_time(&edit, time_parts)) return false;
    } else {
        const u32 mask = archive_number_mask();
        edit.unknown = draft_unknown ? edit.unknown | mask : edit.unknown & ~mask;
        const u32 value = draft_unknown ? 0 : archive_draft;
        if (archive_option == ARCHIVE_PHASE) edit.phase = value;
        else if (archive_option == ARCHIVE_BALLS) edit.balls = value;
        else if (archive_option == ARCHIVE_MULTI) {
            edit.has_multi = true;
            edit.multi = value;
        } else edit.encounters = value;
    }
    return archive_update_fields(archive_index, &edit);
}

static void change_archive_time(u32 pressed)
{
    if (pressed & KEY_X) time_mask ^= UNKNOWN_DATE;
    if (pressed & KEY_Y) time_mask ^= UNKNOWN_CLOCK;
    if (pressed & KEY_DLEFT) time_field = (time_field + 4) % 5;
    if (pressed & KEY_DRIGHT) time_field = (time_field + 1) % 5;
    if (pressed & (KEY_DUP | KEY_DDOWN)) {
        static const unsigned minimum[] = {1, 1, 2000, 0, 0};
        static const unsigned maximum[] = {31, 12, 2100, 23, 59};
        unsigned *value = &time_parts[time_field];
        time_mask &= ~(time_field < 3 ? UNKNOWN_DATE : UNKNOWN_CLOCK);
        if (pressed & KEY_DUP) *value = *value == maximum[time_field] ? minimum[time_field] : *value + 1;
        else *value = *value == minimum[time_field] ? maximum[time_field] : *value - 1;
    }
}

static void draw_archive_time(u8 *base, u32 stride, u32 bpp, unsigned y)
{
    static const char *const fields[] = {"TAG", "MONAT", "JAHR", "STUNDE", "MINUTE"};
    char buf[40];
    snprintf(buf, sizeof buf, "%02u.%02u.%04u", time_parts[0], time_parts[1], time_parts[2]);
    archive_row(base, stride, bpp, y, "DATUM", time_mask & UNKNOWN_DATE ? "UNBEKANNT" : buf);
    snprintf(buf, sizeof buf, "%02u:%02u", time_parts[3], time_parts[4]);
    archive_row(base, stride, bpp, y+14, "UHRZEIT", time_mask & UNKNOWN_CLOCK ? "UNBEKANNT" : buf);
    snprintf(buf, sizeof buf, "AUSWAHL: %s", fields[time_field]);
    line(base, stride, bpp, y+36, buf);
    line(base, stride, bpp, y+52, "LINKS/RECHTS: FELD");
    line(base, stride, bpp, y+66, "HOCH/RUNTER: WERT");
    line(base, stride, bpp, y+80, "X: DATUM   Y: UHRZEIT");
    struct ShinyFind test = {.unknown = time_mask};
    if (!archive_set_time(&test, time_parts))
        line(base, stride, bpp, y+96, "DATUM PRUEFEN");
}

static unsigned archive_value(u8 *base, u32 stride, u32 bpp, unsigned y, const char *label,
                              enum ArchiveOption option, u32 value)
{
    const bool selected = archive_action == ARCHIVE_EDIT && option == archive_option;
    const u32 mask = option == ARCHIVE_PHASE ? UNKNOWN_PHASE : option == ARCHIVE_BALLS ? UNKNOWN_BALLS :
                     option == ARCHIVE_MULTI ? UNKNOWN_MULTI : UNKNOWN_ENCOUNTERS;
    if (selected && draft_unknown) archive_row(base, stride, bpp, y, label, "UNBEKANNT");
    else if (!selected && (!value || (visible_find.unknown & mask))) return y;
    else if (option == ARCHIVE_PHASE) {
        char buffer[32];
        snprintf(buffer, sizeof buffer, "PHASE %lu", (unsigned long)(selected ? archive_draft : value));
        archive_row(base, stride, bpp, y, label, buffer);
    } else archive_number(base, stride, bpp, y, label, selected ? archive_draft : value);
    return y + 14;
}

static void draw_archive_find(u8 *base, u32 stride, u32 bpp)
{
    const struct ShinyFind *find = &visible_find;
    char buffer[64], name[32];
    const char *gender = find->gender == GENDER_MALE || find->gender == GENDER_FEMALE
        ? hunt_gender_name(find->gender) : "";
    snprintf(buffer, sizeof buffer, "%s: %s", archive_filter_labels[archive_method(find->target)],
             hunt_name(find->target, name));
    unsigned y = 57;
    if (strlen(buffer) + strlen(gender) + 2 > 41) {
        line(base, stride, bpp, y, archive_filter_labels[archive_method(find->target)]);
        y += 12;
        strcpy(buffer, hunt_name(find->target, name));
    }
    line(base, stride, bpp, y, buffer);
    right_text(base, stride, bpp, 260, y, gender);
    y += 20;
    const bool editing = archive_action == ARCHIVE_EDIT;
    if (editing && archive_option == ARCHIVE_TIME) {
        draw_archive_time(base, stride, bpp, y);
        return;
    }
    if (find->random) {
        line_at(base, stride, bpp, 26, y, "ZUFALLSFUND");
        y += 14;
    } else {
        if (archive_phase(find))
            y = archive_value(base, stride, bpp, y, "PHASEN-SHINY", ARCHIVE_PHASE, find->phase);
        y = archive_value(base, stride, bpp, y, find->has_multi ? "LOKALER STAND" : "BEGEGNUNGEN",
                          ARCHIVE_ENCOUNTERS, find->encounters);
        if (find->has_multi || (editing && archive_option == ARCHIVE_MULTI))
            y = archive_value(base, stride, bpp, y, "MULTI-BEGEGNUNGEN", ARCHIVE_MULTI, find->multi);
    }
    y = archive_value(base, stride, bpp, y, "GEWORFENE BAELLE", ARCHIVE_BALLS, find->balls) + 8;
    if (archive_action == ARCHIVE_BROWSE) {
        const char *place = hunt_method(find->target) == HUNT_STATIC && (find->target & 1023u) == 132
            ? static_hunt_location(find->target) : find_location_name(find->edition, find->zone);
        if (place) {
            archive_row(base, stride, bpp, y, "FUNDORT", place);
            y += 14;
        }
        if (archive_date(find, buffer)) {
            archive_row(base, stride, bpp, y, find->unknown & UNKNOWN_DATE ? "UHRZEIT" : "DATUM", buffer);
            y += 14;
        }
        const char *edition = find->edition == 1 ? "US" : find->edition == 2 ? "UM" : "";
        if (*edition || find->device[0]) {
            snprintf(buffer, sizeof buffer, "%s%s%s", edition, *edition && find->device[0] ? " / " : "", find->device);
            archive_row(base, stride, bpp, y, "HERKUNFT", buffer);
        }
        if (archive_read_only) line(base, stride, bpp, 203, "SCHREIBGESCH\232TZT");
    } else if (archive_action == ARCHIVE_REACTIVATE) {
        line(base, stride, bpp, y, "JAGD IN DIE KURZLISTE VERSCHIEBEN?");
        line(base, stride, bpp, y + 12, "DIE BALLZAHL WIRD VERWORFEN.");
        if (archive_displaced) {
            line(base, stride, bpp, y + 24, "KURZLISTE VOLL. ENTFERNT WIRD:");
            line(base, stride, bpp, y + 36, hunt_name(archive_displaced, name));
            line(base, stride, bpp, y + 48, hunt_method_name(hunt_method(archive_displaced)));
        }
    } else if (archive_action == ARCHIVE_DELETE) {
        line(base, stride, bpp, y, "DIESEN FUND WIRKLICH LOESCHEN?");
    } else if (editing) {
        line(base, stride, bpp, y + 14, "X: UNBEKANNT / ZAHL");
        line(base, stride, bpp, y, archive_option == ARCHIVE_BALLS
            ? "HOCH/RUNTER: 1  LINKS/RECHTS: 5" : "HOCH/RUNTER: 1  LINKS/RECHTS: 50");
    }
}

static void draw_battle_change(u8 *base, u32 stride, u32 bpp)
{
    const struct BattleChange *p = &battle_change;
    char label[43];
    line(base, stride, bpp, 34, "JAGD IM KAMPF WECHSELN");
    if (p->previous) {
        line(base, stride, bpp, 51, "BISHER:");
        target_label(label, hunt_target_category(p->previous), p->previous);
        line_at(base, stride, bpp, 26, 63, label);
    }
    line(base, stride, bpp, 80, "NEU:");
    if (p->target) target_label(label, hunt_target_category(p->target), p->target);
    else snprintf(label, sizeof label, "AUTO: %s", hunt_method_name(menu_method));
    line_at(base, stride, bpp, 26, 92, label);
    if (p->target && hunt_gender(p->target))
        right_text(base, stride, bpp, 260, 80, hunt_gender_name(hunt_gender(p->target)));
    if (p->target && hunt_method(p->target) == HUNT_GIFT)
        line(base, stride, bpp, 109, "ZAEHLT BEI DER UEBERGABE");
    else if (p->paused) line(base, stride, bpp, 109, "ZAEHLUNG PAUSIERT");
    else draw_count(base, stride, bpp, 109, "BEGEGNUNGEN: +", p->added);
    if (p->target ? hunt_method(p->target) == HUNT_SOS : menu_method == HUNT_SOS) {
        draw_count(base, stride, bpp, 122, "SOS-KETTE: ", p->chain);
        if (!p->events) right_text(base, stride, bpp, 260, 122, "RUFER ZAEHLT NICHT");
    }
    if (p->balls) draw_count(base, stride, bpp, 135, "BAELLE IM KAMPF: ", p->balls);
    if (counter_pending_shiny()) line(base, stride, bpp, 148, "OFFENER FUND BLEIBT BEI DER ALTEN HUNT");
    else if (p->uncertain) line(base, stride, bpp, 148, "ZUORDNUNG PRUEFEN");
    else if (phase_candidate_count) line(base, stride, bpp, 148, "BISHERIGE PHASE BLEIBT ERHALTEN");
    if (battle_confirm) {
        if (battle_delete) line(base, stride, bpp, 164, "ALTE HUNT WIRKLICH LOESCHEN?");
        else if (p->displaced) {
            line(base, stride, bpp, 164, "KURZLISTE VOLL. ENTFERNT WIRD:");
            target_label(label, hunt_target_category(p->displaced), p->displaced);
            line(base, stride, bpp, 177, label);
        } else if (p->uncertain) line(base, stride, bpp, 164, "ERKANNTE BEGEGNUNGEN UEBERNEHMEN?");
        else if (p->balls) line(base, stride, bpp, 164, "BAELLE DER NEUEN HUNT ZUORDNEN?");
        else line(base, stride, bpp, 164, "BISHERIGE PHASE BEIBEHALTEN?");
    } else if (p->previous) {
        menu_row(base, stride, bpp, 164, !battle_delete, "IN KURZLISTE VERSCHIEBEN");
        if (!counter_pending_shiny())
            menu_row(base, stride, bpp, 178, battle_delete, "JAGD DAUERHAFT LOESCHEN");
    }
    if (switch_error) line(base, stride, bpp, 198, "SD ODER KAMPFSTATUS PRUEFEN");
    line(base, stride, bpp, 218, "A: BESTAETIGEN  B: ABBRECHEN");
}

struct HuntTotals {
    u32 finds, hunts, known;
    u64 encounters;
};

struct HuntRecord {
    bool found;
    u32 value;
    struct ShinyFind find;
};

static struct {
    struct HuntTotals totals[FILTER_COUNT];
    u32 phases, random, known_balls;
    u64 balls, device_total, device_start;
    struct HuntRecord shortest, longest, most_balls;
    bool archive_ok, device_ok;
} statistics;
// Six consoles and the unnamed group fit on one screen. For additional
// names, read the next or previous group without allocating an archive-sized buffer.
#define DEVICES_PER_PAGE 7
struct DeviceSummary {
    char name[24];
    u32 count, index;
    struct ShinyFind latest;
};

static struct DevicePage {
    struct DeviceSummary rows[DEVICES_PER_PAGE];
    unsigned count, selected;
    bool reverse, more;
    char boundary[24];
    bool bounded;
} devices;

static bool later_find(const struct ShinyFind *find, const struct ShinyFind *latest)
{
    if (!find->time || (find->unknown & UNKNOWN_DATE)) return false;
    if (!latest->time) return true;
    const u64 day = find->time / 86400000ULL;
    const u64 last_day = latest->time / 86400000ULL;
    if (day != last_day) return day > last_day;
    const bool clock = !(find->unknown & UNKNOWN_CLOCK);
    const bool last_clock = !(latest->unknown & UNKNOWN_CLOCK);
    if (clock != last_clock) return clock;
    return find->time / 60000ULL >= latest->time / 60000ULL;
}

static int device_order(const char *a, const char *b)
{
    return devices.reverse ? strcmp(b, a) : strcmp(a, b);
}

static void collect_device(u32 index, const struct ShinyFind *find, bool other, void *data)
{
    (void)other; (void)data;
    if (devices.bounded && device_order(find->device, devices.boundary) <= 0) return;
    unsigned pos = 0;
    while (pos < devices.count && device_order(devices.rows[pos].name, find->device) < 0)
        ++pos;
    if (pos == devices.count || strcmp(devices.rows[pos].name, find->device)) {
        if (devices.count == DEVICES_PER_PAGE) {
            devices.more = true;
            if (pos == devices.count) return;
            --devices.count;
        }
        struct DeviceSummary *row = &devices.rows[pos];
        memmove(row + 1, row, (devices.count - pos) * sizeof *row);
        ++devices.count;
        *row = (struct DeviceSummary){0};
        strcpy(row->name, find->device);
    }
    struct DeviceSummary *row = &devices.rows[pos];
    ++row->count;
    if (later_find(find, &row->latest)) {
        row->latest = *find;
        row->index = index;
    }
}

static bool viewing_statistics;
static unsigned statistics_page;

static void collect_statistics(u32 index, const struct ShinyFind *find, bool other, void *data)
{
    collect_device(index, find, other, data);
    struct HuntTotals *all = &statistics.totals[FILTER_ALL];
    struct HuntTotals *category = &statistics.totals[archive_method(find->target)];
    ++all->finds;
    ++category->finds;
    if (!(find->unknown & UNKNOWN_BALLS)) {
        ++statistics.known_balls;
        statistics.balls += find->balls;
        if (find->balls && (!statistics.most_balls.found || find->balls > statistics.most_balls.value))
            statistics.most_balls = (struct HuntRecord){true, find->balls, *find};
    }
    if (find->random || archive_phase(find)) {
        if (find->random) ++statistics.random;
        else ++statistics.phases;
        return;
    }
    ++all->hunts;
    ++category->hunts;
    if (find->unknown & (find->has_multi ? UNKNOWN_MULTI : UNKNOWN_ENCOUNTERS)) return;
    const u32 value = find->has_multi ? find->multi : find->encounters;
    ++all->known;
    ++category->known;
    all->encounters += value;
    category->encounters += value;
    if (!statistics.shortest.found || value < statistics.shortest.value)
        statistics.shortest = (struct HuntRecord){true, value, *find};
    if (!statistics.longest.found || value > statistics.longest.value)
        statistics.longest = (struct HuntRecord){true, value, *find};
}

static void open_statistics(bool returning)
{
    bool other_error = false;
    memset(&statistics, 0, sizeof statistics);
    if (returning) {
        devices.count = 0;
        devices.more = false;
    } else memset(&devices, 0, sizeof devices);
    statistics.archive_ok = archive_visit_finds(collect_statistics, NULL, true, &other_error) && !other_error;
    statistics.device_ok = counter_device_stats(&statistics.device_total, &statistics.device_start);
    viewing_statistics = true;
    statistics_page = returning ? 3 : 0;
    devices.selected = 0;
    if (returning) {
        for (unsigned i = 0; i < devices.count; ++i)
            if (!strcmp(devices.rows[i].name, statistics_device)) devices.selected = i;
    }
}

static void move_device(bool up)
{
    if (!devices.count || !statistics.archive_ok) return;
    const bool backwards = up != devices.reverse;
    if (backwards ? devices.selected > 0 : devices.selected + 1 < devices.count) {
        devices.selected += backwards ? -1 : 1;
        return;
    }
    if (!devices.bounded && !devices.more) {
        devices.selected = backwards ? devices.count - 1 : 0;
        return;
    }
    const bool more = backwards ? devices.bounded : devices.more;
    strcpy(devices.boundary, devices.rows[devices.selected].name);
    devices.bounded = more;
    devices.reverse = up;
    devices.count = devices.selected = 0;
    devices.more = false;
    bool other_error;
    statistics.archive_ok = archive_visit_finds(collect_device, NULL, true, &other_error) && !other_error;
}

static void open_device_archive(void)
{
    if (!devices.count || !statistics.archive_ok) return;
    const struct DeviceSummary *row = &devices.rows[devices.selected];
    viewing_statistics = false;
    viewing_archive = true;
    return_to_devices = true;
    reset_archive_filters();
    device_filter = true;
    strcpy(selected_device, row->name);
    strcpy(statistics_device, row->name);
    const u32 *id = row->latest.id;
    scan_archive(row->index, (id[0] | id[1] | id[2] | id[3]) ? id : NULL);
}

static void stats_value(u8 *base, u32 stride, u32 bpp, unsigned x, unsigned y, bool known, u64 value)
{
    char digits[28];
    unsigned i = sizeof digits - 1, count = 0;
    digits[i] = 0;
    do {
        if (count && !(count % 3)) digits[--i] = '.';
        digits[--i] = '0' + value % 10;
        value /= 10;
        ++count;
    } while (value);
    right_text(base, stride, bpp, x, y, known ? digits + i : "-");
}

static void draw_average(u8 *base, u32 stride, u32 bpp, unsigned y, const struct HuntTotals *totals)
{
    const u64 average = totals->known ? (totals->encounters + totals->known / 2) / totals->known : 0;
    stats_value(base, stride, bpp, 260, y, totals->known != 0, average);
}

static void draw_record(u8 *base, u32 stride, u32 bpp, unsigned y, const char *label,
                        const struct HuntRecord *record)
{
    line(base, stride, bpp, y, label);
    if (!record->found) {
        line_at(base, stride, bpp, 26, y + 14, "-");
        return;
    }
    char name[32], text[43];
    snprintf(text, sizeof text, "%.27s", hunt_name(record->find.target, name));
    line_at(base, stride, bpp, 26, y + 14, text);
    stats_value(base, stride, bpp, 260, y + 14, true, record->value);
    const char *category = hunt_target_category(record->find.target);
    line_at(base, stride, bpp, 26, y + 27, category);
    right_text(base, stride, bpp, 260, y + 27, record->find.device);
}

static void draw_devices(u8 *base, u32 stride, u32 bpp)
{
    if (!devices.count) line(base, stride, bpp, 74, "KEINE FUNDE");
    for (unsigned i = 0; i < devices.count; ++i) {
        const unsigned n = devices.reverse ? devices.count - i - 1 : i;
        const struct DeviceSummary *row = &devices.rows[n];
        const unsigned y = 70 + i * 23;
        if (n == devices.selected) line(base, stride, bpp, y, ">");
        line_at(base, stride, bpp, 26, y, row->name[0] ? row->name : "OHNE NAMEN");
        stats_value(base, stride, bpp, 260, y, true, row->count);
        if (!row->latest.time) continue;
        char name[32], date[32];
        line_at(base, stride, bpp, 26, y + 11, hunt_name(row->latest.target, name));
        if (archive_date(&row->latest, date)) {
            date[10] = 0;
            right_text(base, stride, bpp, 260, y + 11, date);
        }
    }
}

static void draw_statistics(u8 *base, u32 stride, u32 bpp)
{
    const struct HuntTotals *all = &statistics.totals[FILTER_ALL];
    const char *const titles[] = {"ALLGEMEIN", "REKORDE", "JAGDMETHODEN", "GERAETE"};
    const char *const pages[] = {"1/4", "2/4", "3/4", "4/4"};
    line(base, stride, bpp, 34, "STATISTIK");
    right_text(base, stride, bpp, 260, 34, pages[statistics_page]);
    line(base, stride, bpp, 52, titles[statistics_page]);
    if (!statistics.archive_ok) {
        line(base, stride, bpp, 80, "SD: ARCHIV NICHT LESBAR");
        return;
    }
    if (statistics_page == 0) {
        archive_number(base, stride, bpp, 70, "SHINY-FUNDE", all->finds);
        archive_number(base, stride, bpp, 84, "PHASEN-SHINYS", statistics.phases);
        archive_number(base, stride, bpp, 98, "ZUFALLSFUNDE", statistics.random);
        archive_number(base, stride, bpp, 118, "ABGESCHLOSSENE JAGDEN", all->hunts);
        line_at(base, stride, bpp, 26, 132, "BEGEGNUNGEN");
        stats_value(base, stride, bpp, 260, 132, all->known != 0, all->encounters);
        line_at(base, stride, bpp, 26, 146, "DURCHSCHNITT PRO JAGD");
        draw_average(base, stride, bpp, 146, all);
        line_at(base, stride, bpp, 26, 160, "GEWORFENE BAELLE");
        stats_value(base, stride, bpp, 260, 160, statistics.known_balls != 0, statistics.balls);
        line_at(base, stride, bpp, 26, 182, "BEGEGNUNGEN BISHER");
        stats_value(base, stride, bpp, 260, 182, statistics.device_ok, statistics.device_total);
        if (statistics.device_ok) {
            unsigned date[5];
            const struct ShinyFind start = {.time = statistics.device_start};
            char label[40];
            if (archive_time_parts(&start, date)) {
                snprintf(label, sizeof label, "DIESES GERAET SEIT %02u.%02u.%04u", date[0], date[1], date[2]);
                line_at(base, stride, bpp, 26, 196, label);
            }
        } else line_at(base, stride, bpp, 26, 196, "SD: GERAETEZAEHLER NICHT LESBAR");
    } else if (statistics_page == 1) {
        draw_record(base, stride, bpp, 74, "KUERZESTE JAGD", &statistics.shortest);
        draw_record(base, stride, bpp, 125, "LAENGSTE JAGD", &statistics.longest);
        draw_record(base, stride, bpp, 176, "MEISTE BAELLE", &statistics.most_balls);
    } else if (statistics_page == 3) {
        right_text(base, stride, bpp, 260, 52, "FUNDE");
        draw_devices(base, stride, bpp);
    } else {
        line_at(base, stride, bpp, 26, 74, "METHODE");
        right_text(base, stride, bpp, 166, 74, "FUNDE");
        right_text(base, stride, bpp, 260, 74, "SCHNITT");
        for (unsigned i = 1; i < FILTER_COUNT; ++i) {
            const unsigned y = 93 + (i - 1) * 17;
            const struct HuntTotals *group = &statistics.totals[i];
            line_at(base, stride, bpp, 26, y, archive_filter_labels[i]);
            stats_value(base, stride, bpp, 166, y, true, group->finds);
            draw_average(base, stride, bpp, y, group);
        }
    }
}

static void draw_reboot(u8 *base, u32 stride, u32 bpp)
{
    line(base, stride, bpp, 34, "3DS VOLLSTAENDIG NEU STARTEN?");
    line(base, stride, bpp, 57, "DU MUSST DEINEN SPIELSTAND SELBST");
    line(base, stride, bpp, 70, "IM SPIEL SPEICHERN.");
    line(base, stride, bpp, 90, "DER SHINYHELFER SICHERT NUR");
    line(base, stride, bpp, 103, "SEINE EIGENEN DATEN.");
    if (reboot_state == REBOOT_CONFIRM) {
        menu_row(base, stride, bpp, 134, reboot_yes, "JA, 3DS NEU STARTEN");
        menu_row(base, stride, bpp, 149, !reboot_yes, "NEIN");
        line(base, stride, bpp, 204, "HOCH/RUNTER: WAHL");
        line(base, stride, bpp, 219, "A: BESTAETIGEN  B: ABBRECHEN");
    } else if (reboot_state == REBOOT_PENDING) {
        line(base, stride, bpp, 135, "PLUGIN-DATEN WERDEN GESICHERT ...");
    } else if (reboot_state == REBOOT_SENT) {
        line(base, stride, bpp, 135, "SICHERUNG GEPRUEFT.");
        line(base, stride, bpp, 151, "NEUSTART ANGEFORDERT.");
    } else {
        if (reboot_state == REBOOT_BACKUP_ERROR)
            line(base, stride, bpp, 135, "SD: SICHERUNG FEHLGESCHLAGEN");
        else {
            char error[40];
            snprintf(error, sizeof error, "NS:S FEHLER 0X%08lX", (unsigned long)reboot_result);
            line(base, stride, bpp, 135, error);
            line(base, stride, bpp, 150, "SICHERUNG GEPRUEFT.");
        }
        line(base, stride, bpp, 175, "NEUSTART ABGEBROCHEN");
        line(base, stride, bpp, 219, "B: ZURUECK");
    }
}

static void panel(u8 *base, u32 stride, u32 bpp)
{
    if (!base) return;
    for (u32 x = 8; x < 267; ++x)
        for (u32 y = 8; y < 237; ++y)
            pixel(base, stride, bpp, x, y, x == 8 || x == 266 || y == 8 || y == 236);
    const bool enabled = atomic_load_explicit(&shiny_sound_only, memory_order_relaxed);
    const char *status = audio_available
        ? (enabled ? "NUR SHINY-SOUND: AN" : "NUR SHINY-SOUND: AUS")
        : "TONFILTER NICHT VERFUEGBAR";
    line(base, stride, bpp, 14, (ultra_sun ? "ULTRA SONNE - SHINYHELFER 0.7.3" : "ULTRA MOND - SHINYHELFER 0.7.3"));
    char name_buffer[32];
    if (viewing_statistics) {
        draw_statistics(base, stride, bpp);
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (reboot_state != REBOOT_CLOSED) {
        draw_reboot(base, stride, bpp);
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (confirming_multi) {
        char label[44];
        line(base, stride, bpp, 34, multi_pending.enabled ? "MULTI: STAND UEBERNEHMEN" : "EINZEL: STAND UEBERNEHMEN");
        line(base, stride, bpp, 53, hunt_name(multi_target, name_buffer));
        draw_count(base, stride, bpp, 71, "GEMEINSAMER STAND: ", multi_draft);
        draw_count(base, stride, bpp, 83, "LOKALER STAND: ", counter_get());
        unsigned y = 105;
        if (multi_pending.enabled) {
            snprintf(label, sizeof label, "GERAET: %u  MULTIPLIER: %u", multi_pending.device, multi_pending.multiplier);
            line(base, stride, bpp, 95, label);
            y = 118;
        }
        line(base, stride, bpp, y, "AUF ALLEN ANDEREN GERAETEN EINTRAGEN:");
        draw_count(base, stride, bpp, y + 13, "  ", multi_draft);
        line(base, stride, bpp, y + 38, "OPTIONEN > GEMEINSAMEN STAND");
        line(base, stride, bpp, y + 50, "UEBERNEHMEN: WERT EINGEBEN");
        line(base, stride, bpp, 214, "A: UEBERNEHMEN  B: ABBRECHEN");
        if (multihunt_error) line(base, stride, bpp, 197, "SD: STAND NICHT GESPEICHERT");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (choosing_mode) {
        line(base, stride, bpp, 34, "ZAEHLMODUS");
        menu_row(base, stride, bpp, 56, !mode_draft, "EINZEL");
        menu_row(base, stride, bpp, 71, mode_draft, "MULTI");
        line(base, stride, bpp, 214, "A: AUSWAHL  B: ZURUECK");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (viewing_multihunt) {
        const struct MultihuntSettings config = multihunt_settings();
        char label[32];
        line(base, stride, bpp, 34, "EINZEL- ODER MULTIHUNTZAEHLER");
        menu_row(base, stride, bpp, 56, multihunt_row == 0,
                 config.enabled ? "ZAEHLMODUS: MULTI" : "ZAEHLMODUS: EINZEL");
        if (config.enabled) {
        snprintf(label, sizeof label, "MULTIPLIER: < %u >", config.multiplier);
        menu_row(base, stride, bpp, 72, multihunt_row == 1, label);
        snprintf(label, sizeof label, "DIESES GERAET IST: < %u >", config.device);
        menu_row(base, stride, bpp, 88, multihunt_row == 2, label);
        }
        if (multihunt_error) line(base, stride, bpp, 132, "SD: EINSTELLUNG NICHT GESPEICHERT");
        line(base, stride, bpp, 199, "A: MODUS  LINKS/RECHTS: ZAHL");
        line(base, stride, bpp, 214, "B: ZURUECK");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (viewing_ap) {
        u32 flags = atomic_load(&ap_flags);
        line(base, stride, bpp, 34, "ERWEITERTER VERZWEIFLER-WARNER");
        menu_row(base, stride, bpp, 54, ap_row == 0, flags & 1 ? "1-AP-WARNUNG: AN" : "1-AP-WARNUNG: AUS");
        menu_row(base, stride, bpp, 69, ap_row == 1, flags & 2 ? "WARNTON: AN" : "WARNTON: AUS");
        if (ap_settings_error) line(base, stride, bpp, 95, "SD: WARNUNG NICHT GESPEICHERT");
        line(base, stride, bpp, 212, "A: UMSCHALTEN  B: ZURUECK");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (viewing_advanced) {
        line(base, stride, bpp, 34, "ERWEITERTE EINSTELLUNGEN");
        menu_row(base, stride, bpp, 54, advanced_item == ADV_MULTI, "EINZEL- ODER MULTIHUNTZAEHLER");
        menu_row(base, stride, bpp, 69, advanced_item == ADV_POPUP,
                 !early_shiny_available ? "SHINY-POPUP NICHT VERFUEGBAR" :
                 (active_alerts() & ALERT_POPUP) ? "SHINY-POPUP: AN" : "SHINY-POPUP: AUS");
        menu_row(base, stride, bpp, 84, advanced_item == ADV_SOUND,
                 !early_sound_available ? "FRUEHER TON NICHT VERFUEGBAR" :
                 (active_alerts() & ALERT_SOUND) ? "FRUEHER SHINY-SOUND: AN" : "FRUEHER SHINY-SOUND: AUS");
        menu_row(base, stride, bpp, 99, advanced_item == ADV_STRUGGLE,
                 !struggle_hook_available ? "VERZWEIFLER NICHT VERFUEGBAR" :
                 atomic_load(&struggle_enabled) ? "VERZWEIFLER-WARNUNG: AN" : "VERZWEIFLER-WARNUNG: AUS");
        menu_row(base, stride, bpp, 114, advanced_item == ADV_FORCE,
                 !shiny_branch ? "SHINY-TEST NICHT VERFUEGBAR" :
                 forced_shiny ? "SHINYS ERZWINGEN: AN" : "SHINYS ERZWINGEN: AUS");
        line(base, stride, bpp, 133, "SOFTRESET-TASTE EINSTELLEN");
        if (input_hook_available) {
            char key_label[40] = "SOFTRESET-TASTE FESTLEGEN: ";
            const char *name = reset_keys[reset_key_choice].name;
            unsigned pos = sizeof "SOFTRESET-TASTE FESTLEGEN: " - 1;
            while (*name) key_label[pos++] = *name++;
            key_label[pos] = 0;
            menu_row(base, stride, bpp, 151, advanced_item == ADV_RESET_KEY, key_label);
            menu_row(base, stride, bpp, 166, advanced_item == ADV_REMAP,
                     reset_remap_enabled ? "REMAPPING: AN" : "REMAPPING: AUS");
        } else {
            line(base, stride, bpp, 151, "  REMAPPING NICHT VERFUEGBAR");
        }
        menu_row(base, stride, bpp, 181, advanced_item == ADV_RESET_GUARD,
                 !input_hook_available || !reset_guard_available()
                     ? "RESET-SCHUTZ NICHT VERFUEGBAR"
                     : reset_guard_enabled ? "SOFTRESET-SCHUTZ: AN" : "SOFTRESET-SCHUTZ: AUS");
        if (advanced_item == ADV_REBOOT) line_at(base, stride, bpp, 8, 200, ">");
        line(base, stride, bpp, 200, "3DS NEU STARTEN");
        if (reset_settings_error)
            line(base, stride, bpp, 212, "SD: RESET NICHT GESPEICHERT");
        else if (struggle_settings_error)
            line(base, stride, bpp, 212, "SD: WARNUNG NICHT GESPEICHERT");
        else if (alert_storage_error)
            line(base, stride, bpp, 212, "SD: HINWEISE NICHT GESPEICHERT");
        if (advanced_item == ADV_RESET_KEY && input_hook_available && !confirming_force) {
            if (!reset_settings_error && !struggle_settings_error && !alert_storage_error)
                line(base, stride, bpp, 212, "LINKS/RECHTS: TASTE FESTLEGEN");
            line(base, stride, bpp, 225, "HOCH/RUNTER: WAHL  A: OK  B: ZURUECK");
        } else
            line(base, stride, bpp, 225, confirming_force ? "ABFRAGE AUF DEM TOUCHSCREEN"
                 : "HOCH/RUNTER: WAHL  A: OK  B: ZURUECK");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (confirming_switch) {
        if (battle_switch) {
            draw_battle_change(base, stride, bpp);
            svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
            return;
        }
        char label[64];
        snprintf(label, sizeof label, "DU HAST %s GEFANGEN.", hunt_name(counter_target(), name_buffer));
        draw_wrapped_hint(base, stride, bpp, 38, label);
        line(base, stride, bpp, 66, "MOECHTEST DU DEN FUND VOR DEM START");
        line(base, stride, bpp, 78, "DER NEUEN HUNT ARCHIVIEREN?");
        menu_row(base, stride, bpp, 100, switch_option == SWITCH_ARCHIVE, "JETZT ARCHIVIEREN");
        menu_row(base, stride, bpp, 114, switch_option == SWITCH_SKIP, "OHNE ARCHIVIERUNG FORTFAHREN");
        menu_row(base, stride, bpp, 128, switch_option == SWITCH_CANCEL, "WECHSEL ABBRECHEN");
        if (switch_error) line(base, stride, bpp, 151, "SD: FUND NICHT GESPEICHERT");
        line(base, stride, bpp, 173, "A: BESTAETIGEN  B: ABBRECHEN");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (confirming_auto) {
        line(base, stride, bpp, 37, "AUTO-ZIEL EINSCHALTEN?");
        line(base, stride, bpp, 57, "AKTUELLE HUNT IN DIE KURZLISTE:");
        line(base, stride, bpp, 71, hunt_name(auto_previous_target, name_buffer));
        line(base, stride, bpp, 93, "KURZLISTE VOLL. ENTFERNT WIRD:");
        line(base, stride, bpp, 107, hunt_name(auto_displaced, name_buffer));
        line(base, stride, bpp, 121, hunt_method_name(hunt_method(auto_displaced)));
        line(base, stride, bpp, 148, "A: BESTAETIGEN  B: ABBRECHEN");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (confirming_abort) {
        line(base, stride, bpp, 49, "AKTUELLE HUNT ABBRECHEN?");
        line(base, stride, bpp, 63, hunt_name(counter_target(), name_buffer));
        if (!abort_confirm_action) {
            menu_row(base, stride, bpp, 83, !abort_delete, "IN KURZLISTE VERSCHIEBEN");
            menu_row(base, stride, bpp, 98, abort_delete, "JAGD DAUERHAFT LOESCHEN");
            line(base, stride, bpp, 124, "A: AUSWAHL  B: ZURUECK");
        } else if (abort_delete) {
            line(base, stride, bpp, 83, "JAGD UND ZAEHLER WIRKLICH LOESCHEN?");
            line(base, stride, bpp, 98, "A: LOESCHEN  B: ABBRECHEN");
        } else {
            line(base, stride, bpp, 83, "KURZLISTE VOLL. ENTFERNT WIRD:");
            line(base, stride, bpp, 97, hunt_name(abort_displaced, name_buffer));
            line(base, stride, bpp, 110, hunt_method_name(hunt_method(abort_displaced)));
            line(base, stride, bpp, 136, "A: BESTAETIGEN  B: ABBRECHEN");
        }
        if (abort_error) line(base, stride, bpp, 158, counter_pending_shiny() ? "OFFENEN FUND ZUERST ARCHIVIEREN" :
            counter_battle_caught() ? "FANG LAEUFT" : "SD: HUNT NICHT GESPEICHERT");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (viewing_recent || choosing_counter || editing_counter) {
        if (viewing_recent) {
            line(base, stride, bpp, 34, "KURZLISTE LAUFENDER JAGDEN");
            if (!recent_count) line(base, stride, bpp, 55, "NOCH KEINE JAGDEN");
            if (recent_action == RECENT_BROWSE) {
                for (unsigned i = 0; i < recent_count; ++i) {
                    char label[43];
                    const enum HuntMethod method = hunt_method(recent_keys[i]);
                    target_label(label, hunt_method_name(method), recent_keys[i]);
                    const bool multi = recent_has_multi[recent_index];
                    const unsigned extra = multi && i > recent_index ? 12 : 0;
                    menu_row(base, stride, bpp, 51 + i * 25 + extra, i == recent_index, label);
                    draw_count(base, stride, bpp, 62 + i * 25 + extra, recent_has_multi[i] ? "    LOKALER STAND: " : "    BEGEGNUNGSSTAND: ", recent_counts[i]);
                    if (multi && i == recent_index)
                        draw_count(base, stride, bpp, 74 + i * 25, "    MULTI-BEGEGNUNGEN: ", recent_multi[i]);
                }
            } else {
                line(base, stride, bpp, 49, hunt_name(recent_keys[recent_index], name_buffer));
                if (recent_action == RECENT_OPTIONS) {
                    menu_row(base, stride, bpp, 69, recent_option == RECENT_RESUME, "JAGD FORTSETZEN");
                    menu_row(base, stride, bpp, 83, recent_option == RECENT_ENCOUNTERS, "BEGEGNUNGEN AENDERN");
                    if (recent_has_multi[recent_index]) {
                        menu_row(base, stride, bpp, 97, recent_option == RECENT_MULTI, "MULTI-BEGEGNUNGEN AENDERN");
                        draw_count(base, stride, bpp, 129, "MULTI-BEGEGNUNGEN: ", recent_multi[recent_index]);
                    }
                    menu_row(base, stride, bpp, recent_has_multi[recent_index] ? 111 : 97,
                             recent_option == RECENT_REMOVE, "JAGD LOESCHEN");
                } else if (recent_action == RECENT_EDIT) {
                    draw_count(base, stride, bpp, 71, recent_option == RECENT_MULTI
                               ? "MULTI-BEGEGNUNGEN: " : "BEGEGNUNGEN: ", recent_draft);
                    line(base, stride, bpp, 88, "HOCH +1  RUNTER -1");
                    line(base, stride, bpp, 102, "LINKS -50  RECHTS +50");
                } else {
                    line(base, stride, bpp, 72, "JAGD AUS DER KURZLISTE LOESCHEN?");
                    line(base, stride, bpp, 86, "DER BEGEGNUNGSSTAND GEHT VERLOREN.");
                }
            }
            if (target_error) line(base, stride, bpp, 199, counter_battle_active() ? "FANG LAEUFT ODER SD PRUEFEN" : "SD: ZIEL NICHT GESPEICHERT");
            else if (recent_count && hunt_method(recent_keys[recent_index]) == HUNT_STATIC &&
                     (recent_action != RECENT_BROWSE || !recent_has_multi[recent_index]))
                line(base, stride, bpp, 199, static_hunt_location(recent_keys[recent_index]));
        } else {
            line(base, stride, bpp, 34, "ZAEHLERSTAENDE BEARBEITEN");
            if (choosing_counter) {
                menu_row(base, stride, bpp, 52, editable_counter == EDIT_ENCOUNTERS, multihunt_settings().enabled ? "LOKALER STAND" : "BEGEGNUNGEN");
                menu_row(base, stride, bpp, 66, editable_counter == EDIT_BALLS, "POKEBAELLE");
                if (counter_can_edit_phases())
                    menu_row(base, stride, bpp, 80, editable_counter == EDIT_PHASES, "PHASEN-SHINYS");
                if (sos_hunt_selected())
                    menu_row(base, stride, bpp, 94, editable_counter == EDIT_SOS_CHAIN, "SOS-KETTE");
                if (multihunt_settings().enabled)
                    menu_row(base, stride, bpp, 108, editable_counter == EDIT_MULTI, "MULTI-BEGEGNUNGEN");
                if (chain_edit_error)
                    line(base, stride, bpp, 127, "SOS-KETTE NUR IM KAMPF AENDERN");
            } else {
                const char *label = editable_counter == EDIT_BALLS ? "POKEBAELLE: " :
                    editable_counter == EDIT_SOS_CHAIN ? "SOS-KETTE: " :
                    editable_counter == EDIT_PHASES ? "PHASEN-SHINYS: " :
                    editable_counter == EDIT_MULTI ? "MULTI-BEGEGNUNGEN: " : multihunt_settings().enabled ? "LOKALER STAND: " : "BEGEGNUNGEN: ";
                draw_count(base, stride, bpp, 89, label, draft_counter);
                line(base, stride, bpp, 112, "HOCH +1  RUNTER -1");
                line(base, stride, bpp, 126, editable_counter == EDIT_BALLS ? "LINKS -5  RECHTS +5" :
                     counter_step() == 10 ? "LINKS -10  RECHTS +10" : "LINKS -50  RECHTS +50");
                if (phase_edit_error) line(base, stride, bpp, 148, "SD: STAND NICHT GESPEICHERT");
            }
        }
        line(base, stride, bpp, 216, editing_counter ? "A: SPEICHERN  B: ABBRECHEN" :
             choosing_counter ? "HOCH/RUNTER: WAHL  A: OK  B: ZURUECK" : "A: OK  B: ZURUECK");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (confirming_find || viewing_archive) {
        if (confirming_find) {
            line(base, stride, bpp, 37, "SHINY-FUND SPEICHERN?");
            line(base, stride, bpp, 53, hunt_name(counter_target(), name_buffer));
            struct ShinyFind pending;
            const bool captured = counter_pending_find(&pending);
            const bool multi = captured ? pending.has_multi : counter_has_multi();
            draw_count(base, stride, bpp, 67, "BEGEGNUNGEN: ", captured ? pending.encounters : counter_get());
            draw_count(base, stride, bpp, 78, "GEWORFENE BAELLE: ", counter_archivable_balls());
            if (multi) draw_count(base, stride, bpp, 90, "MULTI-BEGEGNUNGEN: ", captured ? pending.multi : counter_multi());
            if (captured) {
                char date[32];
                if (archive_date(&pending, date)) line(base, stride, bpp, 103, date);
                const char *place = find_location_name(pending.edition, pending.zone);
                if (place) {
                    char label[64];
                    snprintf(label, sizeof label, "FUNDORT: %s", place);
                    draw_wrapped_hint(base, stride, bpp, 115, label);
                }
            }
            if (captured && counter_pending_paused())
                line(base, stride, bpp, 137, "PAUSE: BAELLE PRUEFEN");
            if (archive_error) line(base, stride, bpp, 149, counter_battle_active()
                ? "ERST NACH DEM KAMPF MOEGLICH" : "SD: FUND NICHT GESPEICHERT");
            line(base, stride, bpp, 164, "A: SPEICHERN  B: ABBRECHEN");
            if (captured && counter_pending_paused())
                line(base, stride, bpp, 181, "LINKS/RECHTS: BAELLE ANPASSEN");
            if (captured && counter_queue_waiting())
                line(base, stride, bpp, 198, "WEITERE FAENGE OFFEN");
        } else {
            line(base, stride, bpp, 37, "ARCHIV");
            if (archive_action == ARCHIVE_BROWSE && archive_matches && !archive_error) {
                char position[36];
                snprintf(position, sizeof position, "EINTRAG %lu/%lu",
                         (unsigned long)archive_ordinal, (unsigned long)archive_matches);
                right_text(base, stride, bpp, 260, 37, position);
            }
            if (archive_action == ARCHIVE_ACTIONS) {
                static const char *const names[] = {
                    "BEGEGNUNGEN AENDERN", "MULTI-BEGEGNUNGEN AENDERN",
                    "GEWORFENE BAELLE AENDERN", "ALS NICHT GEFUNDEN MARKIEREN",
                    "EINTRAG LOESCHEN", "GERAETENAME FESTLEGEN",
                    "ARCHIV EXPORTIEREN", "ARCHIVE IMPORTIEREN", "PHASE AENDERN", "DATUM UND UHRZEIT"
                };
                unsigned y = 53;
                if (archive_option_visible(ARCHIVE_BALLS)) {
                    char heading[64];
                    snprintf(heading, sizeof heading, "DATEN VON %s ANPASSEN",
                             hunt_name(visible_find.target, name_buffer));
                    y = draw_wrapped_hint(base, stride, bpp, y, heading) + 5;
                    for (unsigned n = 0; n < ARCHIVE_OPTION_COUNT; ++n) {
                        const enum ArchiveOption i = archive_order[n];
                        if ((i >= ARCHIVE_DEVICE && i <= ARCHIVE_IMPORT) || !archive_option_visible(i)) continue;
                        menu_row(base, stride, bpp, y, archive_option == i, names[i]);
                        y += 13;
                    }
                    y += 4;
                }
                line(base, stride, bpp, y, "ALLGEMEIN");
                y += 16;
                for (unsigned i = ARCHIVE_DEVICE; i <= ARCHIVE_IMPORT; ++i) {
                    menu_row(base, stride, bpp, y, archive_option == i, names[i]);
                    y += 13;
                }
                if (archive_export_status > 0) {
                    line(base, stride, bpp, 210, exported_name[0] ? exported_name : "GESPEICHERT");
                } else if (archive_export_status < 0) line(base, stride, bpp, 210, "SD: FEHLGESCHLAGEN");
                line(base, stride, bpp, 225, "A: AUSWAHL  B: ZURUECK");
                svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
                return;
            }
            if (name_editing()) {
                line(base, stride, bpp, 60, archive_action == ARCHIVE_NAME ? "DATEINAME EINGEBEN" : "GERAETENAME EINGEBEN");
                line(base, stride, bpp, 80, file_name);
                if (archive_export_status < 0) line(base, stride, bpp, 100, "SD ODER DATEINAME PRUEFEN");
                line(base, stride, bpp, 212, "A: SPEICHERN  B: ZURUECK");
                svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
                return;
            }
            if (archive_action == ARCHIVE_IMPORT_PREVIEW || archive_action == ARCHIVE_IMPORT_RESULT) {
                line(base, stride, bpp, 56, archive_action == ARCHIVE_IMPORT_PREVIEW ? "ARCHIVE IMPORTIEREN?" : "IMPORT ABGESCHLOSSEN");
                draw_count(base, stride, bpp, 79, "DATEIEN: ", import_summary.files);
                draw_count(base, stride, bpp, 95, "NEUE FUNDE: ", import_summary.added);
                draw_count(base, stride, bpp, 111, "DUPLIKATE: ", import_summary.duplicates);
                draw_count(base, stride, bpp, 127, "FEHLERHAFTE DATEIEN: ", import_summary.invalid);
                if (import_summary.invalid) {
                    line(base, stride, bpp, 143, import_summary.last_bad);
                    line(base, stride, bpp, 155, "ALLE FEHLER: IMPORTFEHLER.TXT");
                }
                if (archive_action_error) line(base, stride, bpp, 167, "SD: IMPORT FEHLGESCHLAGEN");
                line(base, stride, bpp, 212, archive_action == ARCHIVE_IMPORT_PREVIEW ? "A: IMPORTIEREN  B: ABBRECHEN" : "B: ZURUECK");
                svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
                return;
            }
            if (archive_error) {
                line(base, stride, bpp, 59, "SD: ARCHIV NICHT LESBAR");
            } else if (archive_matches == 0) {
                line(base, stride, bpp, 59, archive_count ? "KEINE PASSENDEN FUNDE" :
                     "NOCH KEINE SHINY-FUNDE");
            } else {
                draw_archive_find(base, stride, bpp);
            }
            if (archive_action == ARCHIVE_BROWSE) {
                if (archive_other_error) line(base, stride, bpp, 221, "ANDERES ARCHIV NICHT LESBAR");
                else if (archive_backup_failed()) line(base, stride, bpp, 221, "SD: ARCHIV-SICHERUNG FEHLER");
            } else {
                if (archive_action_error) line(base, stride, bpp, 208, archive_option == ARCHIVE_TIME
                    ? "DATUM ODER SD PRUEFEN" : "SD ODER KURZLISTE: ERNEUT PRUEFEN");
                line(base, stride, bpp, 224, "A: BESTAETIGEN  B: ZURUECK");
            }
        }
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (choosing_gender) {
        line(base, stride, bpp, 35, hunt_name(gender_target, name_buffer));
        line(base, stride, bpp, 52, "GESUCHTES GESCHLECHT?");
        menu_row(base, stride, bpp, 74, gender_choice == GENDER_UNKNOWN, "EGAL");
        menu_row(base, stride, bpp, 89, gender_choice == GENDER_MALE, "MAENNLICH");
        menu_row(base, stride, bpp, 104, gender_choice == GENDER_FEMALE, "WEIBLICH");
        line(base, stride, bpp, 135, "HOCH/RUNTER: WAHL  A: OK  B: ZURUECK");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (choosing_target) {
        if (choosing_species && !choosing_local && location_method()) {
            manual_pokemon_menu(base, stride, bpp);
            svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
            return;
        }
        const char *title = target_page == TARGET_ROOT ? "ZIEL" :
            target_page == TARGET_WARP_MENU ? "ULTRAPFORTE" :
            target_page == TARGET_STATIC_MENU ? "STATISCH - ALPHA" :
            menu_method == HUNT_GIFT && target_submenu == STATIC_STARTER ? "STARTER" :
            menu_method == HUNT_WILD ? "WILDE POKEMON" : hunt_method_name(menu_method);
        line(base, stride, bpp, 32, title);
        if (target_page == TARGET_ROOT) {
            menu_row(base, stride, bpp, 48, target_group == TARGET_WARP, "ULTRAPFORTE");
            menu_row(base, stride, bpp, 62, target_group == TARGET_WILD, "WILDE POKEMON");
            menu_row(base, stride, bpp, 76, target_group == TARGET_SOS, "SOS");
            menu_row(base, stride, bpp, 90, target_group == TARGET_STATIC, "STATISCH - ALPHA");
            menu_row(base, stride, bpp, 110, target_group == TARGET_RECENT, "KURZLISTE LAUFENDER JAGDEN");
        } else if (target_page == TARGET_WARP_MENU || target_page == TARGET_STATIC_MENU) {
            const bool warp = target_page == TARGET_WARP_MENU;
            menu_row(base, stride, bpp, 48, target_submenu == 0, warp ? "ULTRABESTIEN" : "STARTER");
            menu_row(base, stride, bpp, 62, target_submenu == 1, warp ? "LEGENDEN" : "STATIC");
            if (!warp) menu_row(base, stride, bpp, 76, target_submenu == STATIC_GIFT, "GESCHENKE");
        } else if (choosing_species && choosing_local) {
            location_heading(base, stride, bpp, 49);
            location_table(base, stride, bpp);
            line(base, stride, bpp, 212, "HOCH/RUNTER: WAHL  A: OK  B: ZURUECK");
            if (target_error)
                line(base, stride, bpp, 224, "SD: ZIEL NICHT GESPEICHERT");
            svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
            return;
        } else if (choosing_species && table_target_selection()) {
            target_selection_table(base, stride, bpp);
            svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
            return;
        } else if (choosing_species) {
            if (menu_method == HUNT_STATIC) target_page_number(base, stride, bpp, search_count + search_hint_count, 1);
            if (draft_target < search_count) {
                const u32 key = search_matches[draft_target];
                const char *name = hunt_name(key, name_buffer);
                menu_row(base, stride, bpp, 58, true, name);
                const struct LocationZone *zone = location_zone();
                if (location_method() && zone && search_query[0] &&
                    !search_target_at_location(key, zone))
                    draw_location_absence(base, stride, bpp, 75, zone->name);
                if (menu_method == HUNT_GIFT) gift_instructions(base, stride, bpp, key, 75);
                if (menu_method == HUNT_STATIC) {
                    line(base, stride, bpp, 75, static_hunt_location(key));
                    line(base, stride, bpp, 89, static_hunt_shiny_locked(key)
                        ? "SHINY-GESPERRT" : "SHINY MOEGLICH");
                }
                if (menu_method == HUNT_STATIC && static_hunt_shiny_locked(key)) {
                    line(base, stride, bpp, 104, "AUCH MIT SCHILLERPIN NICHT SHINY.");
                } else if (menu_method == HUNT_STATIC && (key & 1023u) == 767u) {
                    line(base, stride, bpp, 108, "REISSAUS");
                    draw_wrapped_hint(base, stride, bpp, 123,
                        "EIN WILDES REISSLAUS FLIEHT, WENN SEINE KP VON UEBER DER HAELFTE "
                        "AUF DIE HAELFTE ODER WENIGER SINKEN.");
                } else if (search_hint_count) {
                    draw_search_hint(base, stride, bpp, search_hints[0], menu_method == HUNT_GIFT ? 122 : 104, false);
                } else if (menu_method == HUNT_SOS && search_query[0]) {
                    const u16 id = key & 0xffffu;
                    if (search_hint.key != id) search_hint = describe_search_hint(id);
                    if (search_hint.caller || !(search_hint.categories & (1u << HUNT_SOS)))
                        draw_search_hint(base, stride, bpp, id, 104, false);
                }
            } else {
                if (!search_count && search_hint_count)
                    line(base, stride, bpp, 58, "KEINE AUSWAEHLBAREN TREFFER");
                if (search_hint_count)
                    draw_search_hint(base, stride, bpp, search_hints[draft_target - search_count], 78, true);
            }
            if (!search_count && !search_hint_count)
                line(base, stride, bpp, 58, "KEINE TREFFER");
            if (target_error) line(base, stride, bpp, 199, counter_battle_active() ? "FANG LAEUFT ODER SD PRUEFEN" : "SD: ZIEL NICHT GESPEICHERT");
            line(base, stride, bpp, 212, search_hint_count
                ? "HOCH/RUNTER: TREFFER UND HINWEISE" : "HOCH/RUNTER: WAHL");
            line(base, stride, bpp, 225, draft_target < search_count
                ? "A: OK  B: ZURUECK" : "B: ZURUECK  TOUCH: NAMEN FILTERN");
            svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
            return;
        } else if (menu_method == HUNT_GIFT) {
            const u32 active = counter_target();
            const u32 gift = hunt_method(active) == HUNT_GIFT
                ? active : gift_choice ? gift_choice : hunt_list_key(HUNT_GIFT, 0);
            char choice[43] = "GESCHENK: ";
            const char *name = hunt_name(gift, name_buffer);
            unsigned pos = sizeof "GESCHENK: " - 1;
            while (*name && pos < sizeof choice - 1) choice[pos++] = *name++;
            menu_row(base, stride, bpp, 56, true, choice);
            gift_instructions(base, stride, bpp, gift, 75);
        } else {
            menu_row(base, stride, bpp, 52, target_choice == CHOICE_AUTO,
                     counter_auto_target(menu_method) ? "AUTO-ZIEL: AN" : "AUTO-ZIEL: AUS");
            menu_row(base, stride, bpp, 66, target_choice == CHOICE_MANUAL, "MANUELLE ZIELAUSWAHL");
            if (location_method()) {
                location_heading(base, stride, bpp, 87);
                menu_row(base, stride, bpp, 103 + location_heading_extra(), target_choice == CHOICE_LOCATION, location_choice_name());
            }
        }
        if (target_error || counter_auto_target_error())
            line(base, stride, bpp, 128, counter_battle_active()
                 ? "FANG LAEUFT ODER SD PRUEFEN" : "SD: ZIEL NICHT GESPEICHERT");
        line(base, stride, bpp, 145, "HOCH/RUNTER: WAHL");
        line(base, stride, bpp, 161, "A: OK  B: ZURUECK");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    if (viewing_hunt_options) {
        line(base, stride, bpp, 34, "OPTIONEN");
        menu_row(base, stride, bpp, 56, hunt_option == OPTION_ABORT, "AKTUELLE HUNT ABBRECHEN");
        menu_row(base, stride, bpp, 71, hunt_option == OPTION_COUNTER, "ZAEHLERSTAENDE BEARBEITEN");
        menu_row(base, stride, bpp, 86, hunt_option == OPTION_SHARED, "GEMEINSAMEN STAND UEBERNEHMEN");
        menu_row(base, stride, bpp, 101, hunt_option == OPTION_COUNTING,
                 counting_enabled() ? "BEGEGNUNGEN MITZAEHLEN: AN" : "BEGEGNUNGEN MITZAEHLEN: AUS");
        if (counting_error) line(base, stride, bpp, 116, "SD: SCHALTER NICHT GESPEICHERT");
        line(base, stride, bpp, 133, "HOCH/RUNTER: WAHL  A: OK  B: ZURUECK");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 259 * stride);
        return;
    }
    // Give the main header a further eight pixels for the battery at 100%.
    for (u32 x = 266; x < 275; ++x)
        for (u32 y = 8; y < 237; ++y)
            pixel(base, stride, bpp, x, y, x == 274 || y == 8 || y == 236);
    refresh_battery();
    char battery_label[16];
    if (battery_percent >= 0 && battery_percent <= 100)
        snprintf(battery_label, sizeof battery_label, "AKKU: %u%%", (unsigned)battery_percent);
    else
        snprintf(battery_label, sizeof battery_label, "AKKU: --");
    line_at(base, stride, bpp, 272 - strlen(battery_label) * FONT_WIDTH, 14, battery_label);
    const u32 offset = forced_shiny ? 10 : 0;
    if (forced_shiny) line(base, stride, bpp, 28, "TESTMODUS AKTIV");
    menu_row(base, stride, bpp, 30 + offset, selected_item == MENU_SOUND, status);
    menu_row(base, stride, bpp, 43 + offset, selected_item == MENU_ADVANCED, "ERWEITERTE EINSTELLUNGEN");
    if (encounter_counter_available) {
        menu_row(base, stride, bpp, 56 + offset, selected_item == MENU_TARGET,
                 auto_searching() ? "ZIEL (AUTO: AN)" : "ZIEL");
        menu_row(base, stride, bpp, 69 + offset, selected_item == MENU_FOUND,
                 counter_pending_shiny() ? "SHINY-FANG NOCH NICHT ARCHIVIERT" : "SHINY GEFUNDEN");
        menu_row(base, stride, bpp, 82 + offset, selected_item == MENU_ARCHIVE, "ARCHIV");
        menu_row(base, stride, bpp, 95 + offset, selected_item == MENU_STATISTICS, "STATISTIK");
        const u32 active = counter_target();
        const char *auto_hint = counter_auto_target(HUNT_SOS) ? "NAECHSTER SOS-HELFER WIRD GESUCHT" :
            counter_auto_target(HUNT_LEGEND) ? "NAECHSTE LEGENDAERE BEGEGNUNG WIRD GESUCHT" :
            counter_auto_target(HUNT_BEAST) ? "NAECHSTE ULTRABESTIE WIRD GESUCHT" :
            counter_auto_target(HUNT_WILD) ? "NAECHSTES WILDES POKEMON WIRD GESUCHT" : NULL;
        line(base, stride, bpp, 109 + offset, "AKTUELLE HUNT");
        unsigned location_y = 149 + offset;
        if (auto_hint || !active) {
            line(base, stride, bpp, 126 + offset, auto_hint ? auto_hint : "  KEINE LAUFENDE HUNT");
        } else {
            char target[43];
            target_label(target, hunt_target_category(active), active);
            const enum HuntGender gender = hunt_gender(active);
            if (gender == GENDER_MALE || gender == GENDER_FEMALE) {
                const char *label = hunt_gender_name(gender);
                const size_t length = strlen(target);
                if (length + 2 + strlen(label) <= 39)
                    snprintf(target + length, sizeof target - length, "  %s", label);
                else {
                    const size_t limit = 37 - strlen(label);
                    snprintf(target + limit, sizeof target - limit, "  %s", label);
                }
            }
            target[39] = 0;
            line_at(base, stride, bpp, 26, 122 + offset, target);
            const bool multi = multihunt_settings().enabled;
            const bool show_chain = hunt_method(active) == HUNT_SOS && sos_hook_available;
            const u32 balls = counter_balls();
            const u32 phases = counter_phase_count();
            // Reserve room for the SD warning and footer in the fullest test-mode layout.
            const unsigned spacing = forced_shiny && show_chain && balls && phases ? 10 : 12;
            unsigned y = 134 + offset;
            draw_count(base, stride, bpp, y,
                       multi ? "  MULTI-BEGEGNUNGEN: " : "  BEGEGNUNGEN: ",
                       multi ? counter_multi() : counter_display_encounters());
            if (show_chain) {
                y += spacing;
                draw_count(base, stride, bpp, y, "  SOS-KETTE: ", counter_sos_chain());
            }
            if (balls) {
                y += spacing;
                draw_count(base, stride, bpp, y, "  GEWORFENE BAELLE: ", balls);
            }
            if (phases) {
                y += spacing;
                draw_count(base, stride, bpp, y, "  PHASEN-SHINYS: ", phases);
            }
            y += 14;
            if (selected_item == MENU_OPTIONS) line_at(base, stride, bpp, 26, y, ">");
            line_at(base, stride, bpp, 38, y, "OPTIONEN");
            location_y = y + 18;
        }
        const struct LocationZone *zone = location_zone();
        char place[43];
        snprintf(place, sizeof place, "AKTUELLER ORT: %s", zone ? zone->name : "UNBEKANNT");
        line(base, stride, bpp, location_y, place);
        const enum CounterSaveStatus storage = counter_status();
        const char *warning = NULL;
        if (storage == COUNTER_LOAD_ERROR) warning = "SD-STAND NICHT LESBAR";
        else if (storage == COUNTER_WRITE_ERROR) warning = "SD-SPEICHERN FEHLGESCHLAGEN";
        else if (counter_catch_save_failed()) warning = "SD: FANG NICHT GESPEICHERT";
        else if (counter_auto_target_error()) warning = "SD: ZIEL NICHT GESPEICHERT";
        else if (counting_error) warning = "SD: SCHALTER NICHT GESPEICHERT";
        else if ((hunt_method(active) == HUNT_SOS && !sos_hook_available) ||
                 (hunt_method(active) == HUNT_GIFT && !gift_hook_available))
            warning = "ZAEHLUNG NICHT VERFUEGBAR";
        else if (active && !ball_hook_available) warning = "BALLZAEHLUNG NUR MANUELL";
        if (warning) line(base, stride, bpp, forced_shiny ? 216 : 210, warning);
    } else {
        line(base, stride, bpp, 56 + offset, "ZAEHLER NICHT VERFUEGBAR");
    }
    line(base, stride, bpp, 226, "HOCH/RUNTER: WAHL  A: OK  B: ZU");
    svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 267 * stride);
}

static u32 adjust_value(u32 value, u32 pressed, u32 step, u32 maximum)
{
    if (pressed & KEY_DUP) return value < maximum ? value + 1 : value;
    if (pressed & KEY_DDOWN) return value > 0 ? value - 1 : 0;
    if (pressed & KEY_DRIGHT) return value <= maximum - step ? value + step : maximum;
    if (pressed & KEY_DLEFT) return value >= step ? value - step : 0;
    return value;
}

static void refresh_recent_hunts(void)
{
    recent_count = 0;
    for (unsigned i = 0; i < RECENT_HUNT_LIMIT; ++i) {
        u32 encounters;
        u32 multi;
        bool has_multi;
        const u32 key = counter_recent_hunt(i, &encounters, &multi, &has_multi);
        if (!key) continue;
        recent_keys[recent_count] = key;
        recent_multi[recent_count] = multi;
        recent_has_multi[recent_count] = has_multi;
        recent_counts[recent_count++] = encounters;
    }
    if (recent_index >= recent_count) recent_index = recent_count ? recent_count - 1 : 0;
}

static void accept_multi_stand(void)
{
    multihunt_error = !counter_multi_rebase(multi_target, multi_pending, multi_draft);
    confirming_multi = multihunt_error;
}

static void finish_hunt_choice(void)
{
    atomic_store(&captured_gender, GENDER_UNKNOWN);
    choosing_gender = choosing_target = viewing_recent = false;
    const u32 active = counter_target();
    if (active && hunt_method(active) == HUNT_GIFT) gift_choice = active;
}

// Re-evaluate only the phase classification, without replaying sounds or notices.
static void classify_battle_phases(void)
{
    if (sole_opponent.shiny) observe_phase(&sole_opponent);
    const unsigned used = battle_opponent_count < COUNT(battle_opponents)
        ? battle_opponent_count : COUNT(battle_opponents);
    for (unsigned i = 0; i < used; ++i)
        if (battle_opponents[i].shiny) observe_phase(&battle_opponents[i]);
}

static void handle_battle_change(u32 pressed)
{
    if (pressed & KEY_B) {
        confirming_switch = battle_switch = false;
        return;
    }
    const struct BattleChange *p = &battle_change;
    if (!battle_confirm && p->previous && !counter_pending_shiny() &&
        (pressed & (KEY_DUP | KEY_DDOWN))) battle_delete = !battle_delete;
    if (!(pressed & KEY_A)) return;
    if (!battle_confirm && (battle_delete || p->displaced || p->uncertain || p->balls ||
                            phase_candidate_count)) {
        battle_confirm = true;
        return;
    }
    if (battle_delete && counter_pending_shiny()) {
        battle_delete = battle_confirm = false;
        return;
    }
    if (!counter_commit_battle(p, menu_method, battle_delete)) {
        switch_error = true;
        return;
    }
    if (battle_delete && !counter_remove_recent(p->previous)) target_error = true;
    if (p->target) classify_battle_phases();
    confirming_switch = battle_switch = false;
    battle_target_match = static_encounter && (p->target & 0x3ffffu) == static_encounter;
    choosing_static = !static_encounter && sole_opponent.species == 132 && input_hook_available &&
                      hunt_method(p->target) == HUNT_STATIC && (p->target & 1023u) == 132;
    finish_hunt_choice();
}

static void start_hunt(u32 target, bool ask)
{
    const u32 active = counter_target();
    if (counter_battle_active() && (target != active || !target)) {
        battle_change = counter_preview_battle(target, menu_method);
        if (battle_change.target && battle_change.target == active) {
            target_error = false;
            finish_hunt_choice();
            return;
        }
        if (battle_change.caught) {
            target_error = true;
            return;
        }
        target_error = battle_delete = battle_confirm = switch_error = false;
        confirming_switch = battle_switch = true;
        return;
    }
    if (ask && active && target != active && counter_pending_shiny()) {
        battle_switch = false;
        switch_target = target;
        switch_option = SWITCH_CANCEL;
        switch_error = false;
        confirming_switch = true;
        return;
    }
    if (target) {
        target_error = !counter_select(target);
    } else {
        const u32 displaced = active ? auto_displaced : 0;
        target_error = !counter_toggle_auto_target(menu_method, active, displaced);
    }
    if (!target_error) finish_hunt_choice();
}

static void handle_hunt_switch(u32 pressed)
{
    if (battle_switch) {
        handle_battle_change(pressed);
        return;
    }
    if ((pressed & KEY_B) || ((pressed & KEY_A) && switch_option == SWITCH_CANCEL)) {
        confirming_switch = false;
        return;
    }
    if (pressed & KEY_DUP) switch_option = switch_option == SWITCH_ARCHIVE ? SWITCH_CANCEL : switch_option - 1;
    else if (pressed & KEY_DDOWN) switch_option = switch_option == SWITCH_CANCEL ? SWITCH_ARCHIVE : switch_option + 1;
    if (!(pressed & KEY_A)) return;
    const bool save = switch_option == SWITCH_ARCHIVE;
    u32 index = 0;
    if (save && (!counter_pending_shiny() || !archive_record_find(GENDER_UNKNOWN, &index))) {
        switch_error = true;
        return;
    }
    if (save && counter_pending_shiny()) {
        switch_error = false;
        switch_option = SWITCH_ARCHIVE;
        return;
    }
    confirming_switch = false;
    start_hunt(switch_target, false);
    if (save && !target_error) {
        open_archive(index);
        congratulated_target = visible_find.target;
        congratulations_deadline = svcGetSystemTick() + 536246960ULL;
    }
}

// Use the same nonblocking ns:s session request as the hardware probe.
// The only NS command sent is the system restart from libctru NS_RebootSystem.
static Result request_reboot(void)
{
    bool registered = false;
    const Handle srv = *srvGetSessionHandle();
    if (!srv) return -1;
    Result result = srvIsServiceRegistered(&registered, "ns:s");
    if (R_FAILED(result)) return result;
    if (!registered) return -1;
    u32 *cmd = getThreadCommandBuffer();
    cmd[0] = IPC_MakeHeader(5, 4, 0);
    cmd[1] = 0x733a736eu; // ns:s
    cmd[2] = 0;
    cmd[3] = 4;
    cmd[4] = 1;
    result = svcSendSyncRequest(srv);
    if (R_FAILED(result)) return result;
    if (R_FAILED((Result)cmd[1])) return (Result)cmd[1];
    const Handle ns = cmd[3];
    if (!ns) return -1;
    cmd[0] = IPC_MakeHeader(0x16, 0, 0);
    result = svcSendSyncRequest(ns);
    if (R_SUCCEEDED(result)) result = (Result)cmd[1];
    svcCloseHandle(ns);
    return result;
}

static void perform_reboot(void)
{
    if (reset_settings_error || struggle_settings_error || alert_storage_error ||
        ap_settings_error || counting_error || extra_save_error || !counter_backup_for_restart()) {
        reboot_state = REBOOT_BACKUP_ERROR;
        return;
    }
    reboot_state = REBOOT_SENT;
    reboot_result = request_reboot();
    if (R_FAILED(reboot_result)) reboot_state = REBOOT_SERVICE_ERROR;
}

static void handle_reboot(u32 pressed)
{
    if (reboot_state == REBOOT_SENT) return;
    if (pressed & KEY_B) {
        reboot_state = REBOOT_CLOSED;
    } else if (reboot_state == REBOOT_CONFIRM) {
        if (pressed & (KEY_DUP | KEY_DDOWN)) reboot_yes = !reboot_yes;
        else if (pressed & KEY_A) reboot_state = reboot_yes ? REBOOT_PENDING : REBOOT_CLOSED;
    }
}

static void handle_menu_input(u32 keys)
{
    const u32 chord = KEY_DUP | KEY_B;
    const u32 pressed = keys & ~previous_keys;
    const bool chord_pressed = (keys & chord) == chord && (previous_keys & chord) != chord;
    previous_keys = keys;

    if (atomic_load(&confirming_reset) || choosing_static) return;
    if (atomic_load(&extra_prompt)) {
        if ((extra_flags & EXTRA_PAUSED) && !(extra_flags & (EXTRA_ROLE | EXTRA_DITTO)) &&
            (pressed & (KEY_DLEFT | KEY_DRIGHT))) {
            pending_extra.balls = adjust_value(pending_extra.balls, pressed, 1, BALL_COUNT_MAX);
            extra_save_error = !pending_extra_store(&pending_extra, extra_flags);
        }
        return;
    }

    if (struggle_warning_active()) {
        if (pressed & KEY_X) dismiss_struggle_warning();
        return;
    }

    if (chord_pressed) {
        shown = !shown;
        if (shown) refresh_current_zone();
        editing_counter = false;
        choosing_target = false;
        choosing_counter = false;
        choosing_gender = false;
        viewing_recent = false;
        confirming_abort = false;
        confirming_auto = false;
        confirming_switch = false;
        viewing_hunt_options = false;
        confirming_find = false;
        viewing_archive = false;
        viewing_statistics = false;
        viewing_advanced = false;
        viewing_multihunt = false;
        viewing_ap = false;
        choosing_mode = false;
        confirming_multi = false;
        confirming_force = false;
        reboot_state = REBOOT_CLOSED;
    } else if (shown && viewing_statistics) {
        if (pressed & KEY_B) viewing_statistics = false;
        else if (pressed & (KEY_L | KEY_DLEFT)) statistics_page = (statistics_page + 3) % 4;
        else if (pressed & (KEY_R | KEY_DRIGHT)) statistics_page = (statistics_page + 1) % 4;
        else if (statistics_page == 3) {
            if (pressed & (KEY_DUP | KEY_DDOWN)) move_device(pressed & KEY_DUP);
            else if (pressed & KEY_A) open_device_archive();
        }
    } else if (shown && reboot_state != REBOOT_CLOSED) {
        handle_reboot(pressed);
    } else if (shown && confirming_switch) {
        handle_hunt_switch(pressed);
    } else if (shown && confirming_force) {
        if (pressed & KEY_B) confirming_force = false;
    } else if (shown && confirming_auto) {
        if (pressed & KEY_B) confirming_auto = false;
        else if (pressed & KEY_A) {
            confirming_auto = false;
            start_hunt(0, true);
        }
    } else if (shown && confirming_abort) {
        if (pressed & KEY_B) confirming_abort = false;
        else if (!abort_confirm_action && (pressed & (KEY_DUP | KEY_DDOWN))) {
            abort_delete = !abort_delete;
            abort_error = false;
        } else if (pressed & KEY_A) {
            if (!abort_confirm_action) {
                abort_displaced = archive_reactivation_displaced(counter_target());
                if (abort_delete || abort_displaced) {
                    abort_confirm_action = true;
                    return;
                }
            }
            abort_error = counter_battle_caught() || (abort_delete && counter_pending_shiny()) ||
                !(abort_delete ? counter_remove_recent(counter_target()) : counter_abort());
            if (!abort_error) {
                battle_target_match = false;
                confirming_abort = false;
                viewing_hunt_options = false;
                selected_item = MENU_TARGET;
            }
        }
    } else if (shown && confirming_multi) {
        if (pressed & KEY_B) {
            confirming_multi = false;
            multihunt_error = false;
        } else if (pressed & KEY_A) {
            accept_multi_stand();
        } else {
            multi_draft = adjust_value(multi_draft, pressed, 50, UINT32_MAX);
        }
    } else if (shown && choosing_mode) {
        if (pressed & KEY_B) choosing_mode = false;
        else if (pressed & (KEY_DUP | KEY_DDOWN)) mode_draft = !mode_draft;
        else if (pressed & KEY_A) {
            const struct MultihuntSettings before = multihunt_settings();
            multi_pending = before;
            multi_pending.enabled = mode_draft;
            choosing_mode = false;
            multihunt_row = 0;
            multi_target = counter_target();
            if (multi_target) {
                multi_draft = before.enabled ? counter_multi_round_end() : counter_display_encounters();
                confirming_multi = true;
            } else multihunt_error = !multihunt_configure(multi_pending);
        }
    } else if (shown && viewing_multihunt) {
        if (pressed & KEY_B) viewing_multihunt = false;
        else {
            struct MultihuntSettings config = multihunt_settings();
            unsigned last = config.enabled ? 2 : 0;
            if (pressed & KEY_DUP) multihunt_row = multihunt_row ? multihunt_row - 1 : last;
            else if (pressed & KEY_DDOWN) multihunt_row = multihunt_row < last ? multihunt_row + 1 : 0;
            if (!multihunt_row && (pressed & KEY_A)) {
                mode_draft = config.enabled;
                choosing_mode = true;
            } else if (multihunt_row && (pressed & (KEY_DLEFT | KEY_DRIGHT))) {
                u8 *value = multihunt_row == 1 ? &config.multiplier : &config.device;
                unsigned limit = multihunt_row == 1 ? 6 : config.multiplier;
                unsigned advance = (pressed & KEY_DRIGHT) ? 1 : limit - 1;
                *value = (*value - 1 + advance) % limit + 1;
                if (config.device > config.multiplier) config.device = config.multiplier;
                multihunt_error = !multihunt_configure(config);
            }
        }
    } else if (shown && viewing_ap) {
        if (pressed & KEY_B) viewing_ap = false;
        else if (pressed & (KEY_DUP | KEY_DDOWN)) ap_row ^= 1;
        else if (pressed & KEY_A) {
            u32 flags = atomic_load(&ap_flags) ^ (1u << ap_row);
            ap_settings_error = !save_ap_warning(flags);
            if (!ap_settings_error) {
                atomic_store(&ap_flags, flags);
                if (!(flags & 1)) {
                    LightLock_Lock(&pp_lock);
                    ap_head = 0;
                    atomic_store(&ap_warnings, 0);
                    memset(pp_warned, 0, sizeof pp_warned);
                    LightLock_Unlock(&pp_lock);
                }
                if ((flags & 3u) != 3u) atomic_store(&ap_sound_pending, 0);
            }
        }
    } else if (shown && viewing_advanced) {
        if (advanced_item == ADV_STRUGGLE && (pressed & KEY_Y)) {
            viewing_ap = true; ap_row = 0;
        } else if (pressed & KEY_B) {
            viewing_advanced = false;
        } else {
            if (pressed & (KEY_DUP | KEY_DDOWN)) {
                do {
                    advanced_item = (advanced_item + ((pressed & KEY_DUP) ? ADV_REBOOT : 1)) % (ADV_REBOOT + 1);
                } while ((advanced_item == ADV_POPUP && !early_shiny_available) ||
                         (advanced_item == ADV_SOUND && !early_sound_available) ||
                         (advanced_item == ADV_STRUGGLE && !struggle_hook_available) ||
                         (advanced_item == ADV_FORCE && !shiny_branch) ||
                         (advanced_item >= ADV_RESET_KEY && advanced_item <= ADV_RESET_GUARD && !input_hook_available));
            }

            if (advanced_item == ADV_RESET_KEY && input_hook_available &&
                (pressed & (KEY_DLEFT | KEY_DRIGHT))) {
                const unsigned step = (pressed & KEY_DRIGHT) ? 1 : RESET_KEYS_COUNT - 1;
                const unsigned choice = (reset_key_choice + step) % RESET_KEYS_COUNT;
                change_reset_settings(choice, choice && reset_remap_enabled, reset_guard_enabled);
            } else if (pressed & KEY_A) {
                if (advanced_item == ADV_MULTI) {
                    viewing_multihunt = true;
                    multihunt_row = 0;
                    multihunt_error = false;
                } else if (advanced_item == ADV_REBOOT) {
                    reboot_yes = false;
                    reboot_state = REBOOT_CONFIRM;
                } else if (advanced_item == ADV_REMAP && input_hook_available && reset_key_choice) {
                    change_reset_settings(reset_key_choice, !reset_remap_enabled, reset_guard_enabled);
                } else if (advanced_item == ADV_RESET_GUARD && input_hook_available &&
                           reset_guard_available()) {
                    change_reset_settings(reset_key_choice, reset_remap_enabled, !reset_guard_enabled);
                } else if (advanced_item == ADV_FORCE && shiny_branch) {
                    if (forced_shiny) toggle_forced_shiny();
                    else {
                        force_input[0] = 0;
                        confirming_force = true;
                    }
                } else if (advanced_item == ADV_STRUGGLE && struggle_hook_available) {
                    const bool next = !atomic_load(&struggle_enabled);
                    struggle_settings_error = !save_struggle_warning(next);
                    if (!struggle_settings_error) {
                        atomic_store(&struggle_enabled, next);
                        if (!next) atomic_store(&struggle_warnings, 0);
                    }
                } else if (advanced_item == ADV_POPUP && early_shiny_available) {
                    if (!toggle_alert(ALERT_POPUP)) popup_key = 0;
                } else if (advanced_item == ADV_SOUND && early_sound_available) {
                    toggle_alert(ALERT_SOUND);
                }
            }
        }
    } else if (shown && confirming_find) {
        if (pressed & KEY_B) confirming_find = false;
        else if ((pressed & (KEY_DLEFT | KEY_DRIGHT)) && counter_pending_paused())
            archive_error = !counter_set_balls(adjust_value(counter_archivable_balls(), pressed, 1, BALL_COUNT_MAX));
        else if (pressed & KEY_A) {
            const u32 found = counter_target();
            const unsigned gender = found == atomic_load(&captured_gender_target)
                ? atomic_load(&captured_gender) : GENDER_UNKNOWN;
            u32 index;
            archive_error = !archive_record_find(gender, &index);
            if (!archive_error) {
                congratulated_target = found;
                congratulations_deadline = svcGetSystemTick() + 536246960ULL;
                confirming_find = counter_pending_shiny();
                if (!confirming_find) open_archive(index);
            }
        }
    } else if (shown && viewing_archive) {
        if (pressed & KEY_B) {
            if (archive_action == ARCHIVE_BROWSE) {
                viewing_archive = false;
                if (return_to_devices) {
                    open_statistics(true);
                    return_to_devices = false;
                }
            }
            else if (archive_action == ARCHIVE_ACTIONS) archive_action = ARCHIVE_BROWSE;
            else archive_action = ARCHIVE_ACTIONS;
            archive_action_error = false;
        } else if (archive_action == ARCHIVE_BROWSE) {
            if (pressed & KEY_Y) {
                archive_keyboard_visible = !archive_keyboard_visible;
            } else if (pressed & (KEY_L | KEY_R)) {
                archive_filter = (archive_filter + (pressed & KEY_L ? FILTER_COUNT - 1 : 1)) % FILTER_COUNT;
                refresh_archive(0);
            } else if (pressed & KEY_X) {
                archive_phases_only = !archive_phases_only;
                refresh_archive(0);
            } else if (pressed & KEY_A) {
                archive_action = ARCHIVE_ACTIONS;
                archive_export_status = 0;
                archive_option = archive_option_visible(ARCHIVE_ENCOUNTERS) ? ARCHIVE_ENCOUNTERS :
                    archive_option_visible(ARCHIVE_BALLS) ? ARCHIVE_BALLS : ARCHIVE_DEVICE;
            } else if (archive_matches && (pressed & (KEY_DUP | KEY_DDOWN))) {
                refresh_archive(pressed & KEY_DUP ? archive_previous : archive_next);
            }
        } else if (archive_action == ARCHIVE_ACTIONS) {
            if (pressed & (KEY_DUP | KEY_DDOWN)) {
                unsigned n = 0;
                while (archive_order[n] != archive_option) ++n;
                do {
                    n = (n + ((pressed & KEY_DUP) ? ARCHIVE_OPTION_COUNT - 1 : 1)) % ARCHIVE_OPTION_COUNT;
                    archive_option = archive_order[n];
                } while (!archive_option_visible(archive_option));
            }
            if ((pressed & KEY_A) && archive_option_visible(archive_option)) {
                if (archive_option == ARCHIVE_EXPORT || archive_option == ARCHIVE_DEVICE) {
                    file_name[0] = 0;
                    exported_name[0] = 0;
                    archive_export_status = 0;
                    if (archive_option == ARCHIVE_DEVICE) archive_device_get(file_name);
                    archive_action = archive_option == ARCHIVE_EXPORT ? ARCHIVE_NAME : ARCHIVE_DEVICE_NAME;
                    return;
                }
                if (archive_option == ARCHIVE_IMPORT) {
                    archive_action_error = !archive_import(false, &import_summary);
                    archive_action = ARCHIVE_IMPORT_PREVIEW; return;
                }
                archive_draft = archive_option == ARCHIVE_BALLS ? visible_find.balls :
                    archive_option == ARCHIVE_PHASE ? visible_find.phase :
                    archive_option == ARCHIVE_MULTI ? visible_find.multi : visible_find.encounters;
                draft_unknown = (visible_find.unknown & archive_number_mask()) != 0;
                if (archive_option == ARCHIVE_TIME) {
                    time_field = 0;
                    time_mask = visible_find.unknown & (UNKNOWN_DATE | UNKNOWN_CLOCK);
                    if (!archive_time_parts(&visible_find, time_parts)) {
                        time_mask = UNKNOWN_DATE | UNKNOWN_CLOCK;
                        if (!archive_time_parts(&(struct ShinyFind){.time = osGetTime()}, time_parts))
                            memcpy(time_parts, (unsigned[]){1, 1, 2000, 0, 0}, sizeof time_parts);
                    }
                }
                if (archive_option == ARCHIVE_RESUME) {
                    archive_displaced = archive_reactivation_displaced(visible_find.target);
                    archive_action = ARCHIVE_REACTIVATE;
                } else {
                    archive_action = archive_option == ARCHIVE_REMOVE ? ARCHIVE_DELETE : ARCHIVE_EDIT;
                }
            }
        } else if (name_editing()) {
            if (pressed & KEY_A) accept_name();
        } else if (archive_action == ARCHIVE_IMPORT_PREVIEW || archive_action == ARCHIVE_IMPORT_RESULT) {
            if (archive_action == ARCHIVE_IMPORT_PREVIEW && (pressed & KEY_A)) {
                archive_action_error = !archive_import(true, &import_summary);
                archive_action = ARCHIVE_IMPORT_RESULT;
                refresh_archive(archive_matches ? archive_index : 0);
            }
        } else if (pressed & KEY_A) {
            if (!archive_option_visible(archive_option)) return;
            const bool reactivate = archive_action == ARCHIVE_REACTIVATE;
            const bool remove = reactivate || archive_action == ARCHIVE_DELETE;
            archive_action_error = reactivate
                ? !archive_reactivate_find(archive_index, &visible_find, archive_displaced)
                : remove ? !archive_change_find(archive_index, true, 0, 0, false, 0)
                         : !save_archive_edit();
            if (reactivate && archive_action_error) {
                archive_displaced = archive_reactivation_displaced(visible_find.target);
            }
            if (!archive_action_error) {
                archive_action = ARCHIVE_BROWSE;
                refresh_archive(archive_index);
            }
        } else if (archive_action == ARCHIVE_EDIT) {
            if (archive_option == ARCHIVE_TIME) change_archive_time(pressed);
            else if (pressed & KEY_X) draft_unknown = !draft_unknown;
            else if (pressed & (KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT)) {
                draft_unknown = false;
                archive_draft = adjust_value(archive_draft, pressed, archive_option == ARCHIVE_BALLS ? 5 : 50,
                    archive_option == ARCHIVE_BALLS ? BALL_COUNT_MAX : archive_option == ARCHIVE_PHASE ? PHASE_MAX : UINT32_MAX);
            }
            if (archive_option == ARCHIVE_PHASE && !draft_unknown && !archive_draft) archive_draft = 1;
            archive_action_error = false;
        }
    } else if (shown && viewing_recent) {
        if (pressed & KEY_B) {
            if (recent_action == RECENT_BROWSE) viewing_recent = false;
            else recent_action = recent_action == RECENT_OPTIONS ? RECENT_BROWSE : RECENT_OPTIONS;
            target_error = false;
        } else if (recent_action == RECENT_BROWSE) {
            if ((pressed & KEY_DUP) && recent_count) recent_index = recent_index ? recent_index - 1 : recent_count - 1;
            else if ((pressed & KEY_DDOWN) && recent_count) recent_index = (recent_index + 1) % recent_count;
            else if ((pressed & KEY_A) && recent_count) {
                recent_option = 0;
                recent_action = RECENT_OPTIONS;
            }
        } else if (recent_action == RECENT_OPTIONS) {
            if (pressed & KEY_DUP) recent_option = recent_option ? recent_option - 1 : RECENT_REMOVE;
            else if (pressed & KEY_DDOWN) recent_option = recent_option < RECENT_REMOVE ? recent_option + 1 : RECENT_RESUME;
            if (recent_option == RECENT_MULTI && !recent_has_multi[recent_index])
                recent_option = pressed & KEY_DUP ? RECENT_ENCOUNTERS : RECENT_REMOVE;
            if (pressed & KEY_A) {
                if (recent_option == RECENT_RESUME) {
                    start_hunt(recent_keys[recent_index], true);
                } else if (recent_option != RECENT_REMOVE) {
                    recent_draft = recent_option == RECENT_MULTI
                        ? recent_multi[recent_index] : recent_counts[recent_index];
                    recent_action = RECENT_EDIT;
                } else {
                    recent_action = RECENT_DELETE;
                }
            }
        } else if (pressed & KEY_A) {
            const u32 key = recent_keys[recent_index];
            target_error = recent_action == RECENT_EDIT
                ? !(recent_option == RECENT_MULTI ? counter_edit_multi(key, recent_draft)
                                                   : counter_edit_recent(key, recent_draft))
                : (key == counter_target() && counter_battle_caught()) ||
                  (key == counter_target() && counter_pending_shiny()) || !counter_remove_recent(key);
            if (!target_error) {
                refresh_recent_hunts();
                recent_action = RECENT_BROWSE;
            }
        } else if (recent_action == RECENT_EDIT) {
            recent_draft = adjust_value(recent_draft, pressed, 50, UINT32_MAX);
        }
    } else if (shown && choosing_gender) {
        if (pressed & KEY_B) choosing_gender = false;
        else if (pressed & KEY_DUP) gender_choice = gender_choice > GENDER_UNKNOWN ? gender_choice - 1 : GENDER_FEMALE;
        else if (pressed & KEY_DDOWN) gender_choice = gender_choice < GENDER_FEMALE ? gender_choice + 1 : GENDER_UNKNOWN;
        else if (pressed & KEY_A) {
            start_hunt(hunt_with_gender(gender_target, gender_choice), true);
        }
    } else if (shown && choosing_target) {
        if (target_page == TARGET_METHOD && location_method()) {
            static u64 next_location_refresh;
            const u64 now = svcGetSystemTick();
            if (pressed || now >= next_location_refresh) {
                refresh_current_zone();
                next_location_refresh = now + 67061740ULL;
            }
        }
        if (pressed & KEY_B) {
            if (choosing_species) {
                choosing_species = false;
                choosing_local = false;
                if (menu_method == HUNT_STATIC || menu_method == HUNT_GIFT)
                    target_page = TARGET_STATIC_MENU;
            } else if (target_page == TARGET_ROOT) {
                choosing_target = false;
            } else if (target_page == TARGET_METHOD && target_group == TARGET_WARP) {
                target_page = TARGET_WARP_MENU;
            } else if (target_page == TARGET_METHOD && target_group == TARGET_STATIC) {
                target_page = TARGET_STATIC_MENU;
            } else {
                target_page = TARGET_ROOT;
            }
            target_error = false;
        } else if (target_page == TARGET_ROOT) {
            if (pressed & KEY_DUP) target_group = target_group > TARGET_WARP ? target_group - 1 : TARGET_RECENT;
            else if (pressed & KEY_DDOWN) target_group = target_group < TARGET_RECENT ? target_group + 1 : TARGET_WARP;
            if (pressed & KEY_A) {
                if (target_group == TARGET_RECENT) {
                    recent_index = 0;
                    recent_action = RECENT_BROWSE;
                    refresh_recent_hunts();
                    viewing_recent = true;
                } else if (target_group == TARGET_WARP || target_group == TARGET_STATIC) {
                    target_page = target_group == TARGET_WARP ? TARGET_WARP_MENU : TARGET_STATIC_MENU;
                    target_submenu = 0;
                } else {
                    menu_method = target_group == TARGET_WILD ? HUNT_WILD : HUNT_SOS;
                    target_page = TARGET_METHOD;
                    target_choice = CHOICE_AUTO;
                    refresh_current_zone();
                }
            }
        } else if (target_page == TARGET_WARP_MENU || target_page == TARGET_STATIC_MENU) {
            const bool warp = target_page == TARGET_WARP_MENU;
            const unsigned last = warp ? 1 : STATIC_GIFT;
            if (pressed & KEY_DUP) target_submenu = target_submenu ? target_submenu - 1 : last;
            else if (pressed & KEY_DDOWN) target_submenu = target_submenu < last ? target_submenu + 1 : 0;
            if (pressed & KEY_A) {
                menu_method = warp ? (target_submenu ? HUNT_LEGEND : HUNT_BEAST)
                    : (target_submenu == STATIC_ENCOUNTER ? HUNT_STATIC : HUNT_GIFT);
                target_page = TARGET_METHOD;
                target_choice = CHOICE_AUTO;
                if (!warp) open_species(false);
            }
        } else if (choosing_species) {
            const bool manual = !choosing_local && location_method();
            const unsigned total = manual ? manual_count : search_count + search_hint_count;
            if ((pressed & KEY_A) && target_selectable()) {
                accept_target();
            } else if (total && (pressed & KEY_DUP)) {
                draft_target = draft_target == 0 ? total - 1 : draft_target - 1;
                detail_page = 0;
                target_error = false;
            } else if (total && (pressed & KEY_DDOWN)) {
                draft_target = draft_target + 1 == total ? 0 : draft_target + 1;
                detail_page = 0;
                target_error = false;
            } else if (manual && total && (pressed & KEY_DLEFT) && detail_page) {
                --detail_page;
            } else if (manual && total && (pressed & KEY_DRIGHT) && detail_page + 1 < detail_pages) {
                ++detail_page;
            }
        } else if (menu_method == HUNT_GIFT) {
            if (pressed & KEY_A) open_species(false);
        } else {
            const enum TargetChoice last = location_method() ? CHOICE_LOCATION : CHOICE_MANUAL;
            if (pressed & KEY_DUP) target_choice = target_choice > CHOICE_AUTO ? target_choice - 1 : last;
            else if (pressed & KEY_DDOWN) target_choice = target_choice < last ? target_choice + 1 : CHOICE_AUTO;
            if (pressed & KEY_A) {
                if (target_choice == CHOICE_AUTO) {
                    auto_previous_target = counter_target();
                    auto_displaced = auto_previous_target && !counter_auto_target(menu_method)
                        ? archive_reactivation_displaced(auto_previous_target) : 0;
                    if (auto_displaced && !counter_battle_active()) confirming_auto = true;
                    else {
                        start_hunt(0, true);
                    }
                } else open_species(target_choice == CHOICE_LOCATION);
            }
        }
    } else if (shown && choosing_counter) {
        const bool phases = counter_can_edit_phases();
        const bool chain = sos_hunt_selected();
        const enum EditableCounter last = multihunt_settings().enabled ? EDIT_MULTI :
            chain ? EDIT_SOS_CHAIN : phases ? EDIT_PHASES : EDIT_BALLS;
        if (editable_counter > last) editable_counter = last;
        if (pressed & KEY_B) choosing_counter = false;
        else if (pressed & (KEY_DUP | KEY_DDOWN)) {
            do {
                editable_counter = (editable_counter + ((pressed & KEY_DUP) ? last : 1)) % (last + 1);
            } while ((editable_counter == EDIT_SOS_CHAIN && !chain) ||
                     (editable_counter == EDIT_PHASES && !phases));
            chain_edit_error = false;
        } else if ((pressed & KEY_A) && counter_target()) {
            chain_edit_error = editable_counter == EDIT_SOS_CHAIN && !counter_can_edit_sos_chain();
            if (!chain_edit_error) {
                choosing_counter = false;
                editing_counter = true;
                phase_edit_error = false;
                draft_counter = editable_counter_value();
            }
        }
    } else if (shown && editing_counter) {
        if (pressed & KEY_B) {
            editing_counter = false;
            choosing_counter = true;
            phase_edit_error = false;
            chain_edit_error = false;
        }
        else if (pressed & KEY_A) {
            if ((editable_counter == EDIT_PHASES && !counter_set_phases(draft_counter)) ||
                (editable_counter == EDIT_MULTI && !counter_edit_multi(counter_target(), draft_counter))) {
                phase_edit_error = true;
                return;
            }
            if (editable_counter == EDIT_BALLS) {
                if (!counter_set_balls(draft_counter)) { phase_edit_error = true; return; }
            }
            else if (editable_counter == EDIT_SOS_CHAIN) {
                chain_edit_error = !counter_set_sos_chain(draft_counter);
                choosing_counter = chain_edit_error;
            } else if (editable_counter == EDIT_ENCOUNTERS) {
                if (!multihunt_settings().enabled && counter_has_multi()) {
                    if (!counter_edit_multi(counter_target(), draft_counter)) { phase_edit_error = true; return; }
                }
                else counter_set(draft_counter);
            }
            editing_counter = false;
        } else {
            const bool balls = editable_counter == EDIT_BALLS;
            draft_counter = adjust_value(draft_counter, pressed, counter_step(),
                                         balls ? BALL_COUNT_MAX : editable_counter == EDIT_PHASES ? PHASE_MAX : UINT32_MAX);
        }
    } else if (shown && viewing_hunt_options) {
        if ((pressed & KEY_B) || !counter_target()) viewing_hunt_options = false;
        else {
            if (pressed & KEY_DUP) hunt_option = hunt_option > OPTION_ABORT ? hunt_option - 1 : OPTION_COUNTING;
            else if (pressed & KEY_DDOWN) hunt_option = hunt_option < OPTION_COUNTING ? hunt_option + 1 : OPTION_ABORT;
            if (pressed & KEY_A) {
                if (hunt_option == OPTION_ABORT) {
                    abort_error = false;
                    abort_delete = abort_confirm_action = false;
                    abort_displaced = 0;
                    confirming_abort = true;
                } else if (hunt_option == OPTION_COUNTER) {
                    editable_counter = EDIT_ENCOUNTERS;
                    chain_edit_error = false;
                    choosing_counter = true;
                } else if (hunt_option == OPTION_SHARED) {
                    multi_target = counter_target();
                    multi_pending = multihunt_settings();
                    multi_draft = multi_pending.enabled ? counter_multi_round_end() : counter_display_encounters();
                    confirming_multi = true;
                    multihunt_error = false;
                } else {
                    counting_error = !counter_toggle_counting();
                }
            }
        }
    } else if (shown) {
        if (pressed & KEY_B) {
            shown = false;
        } else {
            const u32 active = counter_target();
            const enum MenuItem last = encounter_counter_available
                ? (active && !auto_searching() ? MENU_OPTIONS : MENU_STATISTICS) : MENU_ADVANCED;
            if (selected_item > last) selected_item = last;
            if (pressed & KEY_DUP) selected_item = selected_item > MENU_SOUND ? selected_item - 1 : last;
            else if (pressed & KEY_DDOWN) selected_item = selected_item < last ? selected_item + 1 : MENU_SOUND;

            if (pressed & KEY_A) {
                if (selected_item == MENU_FOUND) {
                    confirming_find = counter_target() != 0;
                    archive_error = false;
                } else if (selected_item == MENU_STATISTICS) {
                    open_statistics(false);
                } else if (selected_item == MENU_ARCHIVE) {
                    open_archive(0);
                } else if (selected_item == MENU_TARGET) {
                    const enum HuntMethod method = hunt_method(active);
                    target_group = method == HUNT_SOS || counter_auto_target(HUNT_SOS) ? TARGET_SOS :
                        method == HUNT_WILD || counter_auto_target(HUNT_WILD) ? TARGET_WILD :
                        method == HUNT_STATIC || method == HUNT_GIFT ? TARGET_STATIC : TARGET_WARP;
                    target_page = TARGET_ROOT;
                    target_choice = CHOICE_AUTO;
                    choosing_species = false;
                    target_error = false;
                    choosing_target = true;
                } else if (selected_item == MENU_OPTIONS) {
                    hunt_option = OPTION_ABORT;
                    viewing_hunt_options = true;
                } else if (selected_item == MENU_ADVANCED) {
                    viewing_advanced = true;
                } else if (audio_available) {
                    const bool enabled = atomic_load_explicit(&shiny_sound_only, memory_order_relaxed);
                    atomic_store_explicit(&shiny_sound_only, !enabled, memory_order_relaxed);
                }
            }
        }
    }
}
 
static void choose_sos_role(bool helper)
{
    const u32 active = counter_target();
    const u32 species = pending_extra.target & 1023u;
    const u32 form = (pending_extra.target >> 10) & 63u;
    const enum HuntMethod method = hunt_method(active);
    if (active && (method == HUNT_WILD || (method == HUNT_SOS && helper)) &&
        hunt_matches(active, species, form, pending_extra.gender)) {
        extra_save_error = !counter_resolve_catch(&pending_extra, extra_flags & EXTRA_PAUSED);
        if (!extra_save_error) {
            pending_extra_clear();
            atomic_store(&extra_prompt, false);
        }
        return;
    }
    if (helper) pending_extra.target = hunt_key(HUNT_SOS, species, form);
    if (active && ((method == HUNT_SOS && helper) || (method == HUNT_WILD && !helper))) {
        u32 phase = 0;
        unsigned matches = 0;
        const unsigned used = phase_candidate_count < COUNT(phase_candidates)
            ? phase_candidate_count : COUNT(phase_candidates);
        for (unsigned i = 0; i < used; ++i) {
            const struct ShinyFind *candidate = &phase_candidates[i].find;
            if (candidate->target == pending_extra.target && candidate->gender == pending_extra.gender) {
                phase = candidate->phase;
                ++matches;
            }
        }
        if (matches > 1) phase = counter_phase_count();
        if (!phase) phase = counter_add_phase(active);
        if (phase) {
            pending_extra.phase = phase;
            pending_extra.random = false;
            pending_extra.encounters = counter_get();
            pending_extra.has_multi = counter_has_multi();
            pending_extra.multi = counter_multi();
        }
    }
    extra_flags &= ~EXTRA_ROLE;
    extra_save_error = !pending_extra_store(&pending_extra, extra_flags);
}

static void choose_ditto(u32 x, u32 y)
{
    if (x < 32 || x >= 288 || y < 130 || y >= 210) return;
    const unsigned index = 1 + (x >= 160) + 2 * (y >= 170);
    const u32 key = hunt_list_key(HUNT_STATIC, index);
    if (choosing_static) {
        static_encounter = key;
        battle_target_match = (counter_target() & 0x3ffffu) == key;
        counter_observe_static(key, sole_opponent.gender);
        choosing_static = false;
    } else {
        pending_extra.target = key;
        extra_flags &= ~EXTRA_DITTO;
        extra_save_error = !pending_extra_store(&pending_extra, extra_flags);
    }
}

void filter_game_input(u8 *manager)
{
    if (!pad_state) return;
    const u32 keys = *pad_state;
    const bool warning = struggle_warning_active();
    const bool reset_modal = atomic_load(&confirming_reset);
    const bool extra_modal = atomic_load(&extra_prompt) || choosing_static;
    const bool was_shown = shown;
    handle_menu_input(keys);

    // CTR_DeviceManager has eight pad states and eight touch states.
    volatile u32 *pad = (volatile u32 *)(manager + 0x80);
    volatile u32 *touch = (volatile u32 *)(manager + 0x110);
    const s16 stick_x = (s16)pad[3];
    const s16 stick_y = (s16)(pad[3] >> 16);
    const bool touching = (touch[1] & 0xffu) != 0;
    bool send_reset = false;
    bool consume_reset = reset_modal || extra_modal;
    const u32 reset_key = reset_keys[reset_key_choice].bit;
    const u32 menu_chord = KEY_DUP | KEY_B;
    const u32 sampled_pressed = pad[1];
    const bool reserved_chord = ((keys | pad[0] | sampled_pressed) & menu_chord) == menu_chord;
    if (reset_samples && !reset_modal && !extra_modal && !warning && !shown && !reserved_chord) {
        // Keep the accepted reset held across the touch release and raw HID samples.
        consume_reset = true;
    } else if (!reset_modal && !extra_modal) {
        const u32 chord = KEY_L | KEY_R;
        const u32 game_keys = keys | pad[0] | sampled_pressed;
        const bool original = (game_keys & chord) == chord && (game_keys & (KEY_START | KEY_SELECT));
        const bool guarded = reset_guard_enabled && reset_guard_available() &&
            (atomic_load(&enemy_shiny) || counter_protected_sos_chain());
        const bool available = reset_remap_enabled && reset_key &&
            (!reset_guard_enabled || reset_guard_available());
        if (original && guarded && !was_shown && !shown && !warning && !wait_for_release && !reserved_chord && !choosing_static) {
            reset_key_armed = false;
            reset_output = chord | (game_keys & KEY_START ? KEY_START : KEY_SELECT);
            consume_reset = true;
            atomic_store(&confirming_reset, true);
        } else if (!available || was_shown || shown || warning || wait_for_release || touching || reserved_chord || original) {
            reset_key_armed = false;
            reset_samples = 0;
        } else {
            // The game's pressed mask can retain a tap between two raw HID reads.
            if (keys == reset_key || (!keys && sampled_pressed == reset_key))
                reset_key_armed = true;
            if (reset_key_armed) {
                consume_reset = true;
                if (!(keys & reset_key)) {
                    reset_key_armed = false;
                    reset_output = RESET_COMBO;
                    if (reset_guard_enabled && (atomic_load(&enemy_shiny) || counter_protected_sos_chain()))
                        atomic_store(&confirming_reset, true);
                    else
                        send_reset = true;
                }
            }
        }
    } else {
        reset_key_armed = false;
        reset_samples = 0;
    }
    if (touching && !touch_held) {
        const u32 x = touch[0] & 0xffffu;
        const u32 y = touch[0] >> 16;
        if (reset_modal) {
            if (y >= 168 && y < 218 && x >= 30 && x < 290) {
                if (x < 140) {
                    send_reset = atomic_load(&confirming_reset) && !keys &&
                        (atomic_load(&enemy_shiny) || counter_protected_sos_chain());
                }
                if (x < 140 || x >= 180) atomic_store(&confirming_reset, false);
            }
        } else if (choosing_static || (extra_modal && (extra_flags & EXTRA_DITTO))) {
            choose_ditto(x, y);
        } else if (extra_modal && (extra_flags & EXTRA_ROLE)) {
            if (y >= 168 && y < 218 && ((x >= 30 && x < 140) || (x >= 180 && x < 290)))
                choose_sos_role(x >= 180);
        } else if (extra_modal) {
            if (y >= 168 && y < 218 && x >= 30 && x < 140) {
                u32 index;
                extra_save_error = !archive_record_extra(&pending_extra, &index);
                if (!extra_save_error) {
                    shown = true;
                    choosing_target = choosing_gender = viewing_recent = confirming_find = false;
                    viewing_hunt_options = choosing_counter = editing_counter = false;
                    confirming_switch = confirming_auto = confirming_abort = confirming_multi = confirming_force = false;
                    viewing_ap = viewing_multihunt = viewing_advanced = false;
                    reboot_state = REBOOT_CLOSED;
                    viewing_statistics = false;
                    open_archive(index);
                    congratulated_target = pending_extra.target;
                    congratulations_deadline = svcGetSystemTick() + 536246960ULL;
                    atomic_store(&extra_prompt, false);
                }
            } else if (y >= 168 && y < 218 && x >= 180 && x < 290) {
                extra_save_error = !pending_extra_clear();
                if (!extra_save_error) atomic_store(&extra_prompt, false);
            }
        } else if (warning) {
            if (!(keys & KEY_X) && x >= 119 && x < 201 && y >= 167 && y < 220)
                dismiss_struggle_warning();
        } else {
            if (shown && confirming_multi) {
                if (x >= 58 && x < 262 && y >= 190 && y < 224) {
                    accept_multi_stand();
                } else if (x >= 58 && x < 262 && y >= 38 && y < 190 &&
                    (x - 58) % 68 < 64 && (y - 38) % 38 < 34) {
                    const unsigned column = (x - 58) / 68;
                    const unsigned row = (y - 38) / 38;
                    const unsigned index = row * 3 + column;
                    if (index == 9) multi_draft = 0;
                    else if (index == 11) multi_draft /= 10;
                    else {
                        const unsigned digit = index == 10 ? 0 : index + 1;
                        if (multi_draft <= (UINT32_MAX - digit) / 10)
                            multi_draft = multi_draft * 10 + digit;
                    }
                }
            } else if (!confirming_switch && reboot_state == REBOOT_CLOSED)
                keyboard_touch(x, y);
        }
    }
    touch_held = touching;
    if (shown || warning || reset_modal || extra_modal || choosing_static || atomic_load(&confirming_reset)) wait_for_release = true;
    if (!shown && !warning && !keys && !touching && !atomic_load(&confirming_reset) && !choosing_static &&
        stick_x >= -15 && stick_x <= 15 && stick_y >= -15 && stick_y <= 15)
        wait_for_release = false;
    if (send_reset) reset_samples = RESET_HOLD_SAMPLES;
    if (!wait_for_release && !consume_reset && !reset_samples) return;

    for (unsigned i = 0; i < 32; ++i) pad[i] = 0;
    for (unsigned i = 0; i < 16; ++i) touch[i] = 0;
    if (reset_samples) {
        // Emit one press edge and let the game see the held chord on subsequent calls.
        pad[0] = reset_output;
        if (reset_samples == RESET_HOLD_SAMPLES) pad[1] = reset_output;
        --reset_samples;
    }
}

static void touch_button(u8 *base, u32 stride, u32 bpp, unsigned x, unsigned y,
                         unsigned width, unsigned height, const char *label)
{
    for (unsigned dx = 0; dx < width; ++dx)
        for (unsigned dy = 0; dy < height; ++dy)
            pixel(base, stride, bpp, x + dx, y + dy,
                  !dx || !dy || dx == width - 1 || dy == height - 1);
    line_at(base, stride, bpp, x + (width - strlen(label) * FONT_WIDTH) / 2,
            y + (height - FONT_HEIGHT) / 2, label);
}

static void draw_keyboard(u8 *base, u32 stride, u32 bpp, const char *query)
{
    if (!base) return;
    for (unsigned x = 8; x < 312; ++x)
        for (unsigned y = name_editing() ? 8 : 33; y < 181; ++y)
            pixel(base, stride, bpp, x, y, x == 8 || x == 311 || y == (name_editing() ? 8 : 33) || y == 180);
    char label[40];
    snprintf(label, sizeof label, "%s: %s", confirming_force ? "EINGABE" : name_editing() ? "NAME" : "SUCHE", query);
    line(base, stride, bpp, name_editing() ? 20 : 43, label);
    if (name_editing()) {
        for (unsigned i = 0; i < 10; ++i) {
            char digit[2] = {(char)("1234567890"[i]), 0};
            for (unsigned x = 14+25*i; x < 38+25*i; ++x)
                for (unsigned y = 41; y < 66; ++y)
                    if (y == 41 || y == 65 || x == 14+25*i || x == 37+25*i) pixel(base, stride, bpp, x, y, true);
            line(base + (14+25*i)*stride, stride, bpp, 48, digit);
        }
    }
    for (unsigned r = 0; r < sizeof keyboard_rows / sizeof keyboard_rows[0]; ++r) {
        const struct KeyRow *row = &keyboard_rows[r];
        for (unsigned i = 0; row->keys[i]; ++i) {
            const unsigned key = row->keys[i];
            if (key == ' ') continue;
            const unsigned x = row->x + i * KEY_WIDTH;
            const unsigned y = row->y;
            for (unsigned dx = 0; dx < KEY_WIDTH - 1; ++dx)
                for (unsigned dy = 0; dy < KEY_HEIGHT; ++dy)
                    if (dx == 0 || dy == 0 || dx == KEY_WIDTH - 2 || dy == KEY_HEIGHT - 1)
                        pixel(base, stride, bpp, x + dx, y + dy, true);
            const unsigned letter = key == LETTER_UMLAUT_U ? 0x9A
                : key == LETTER_UMLAUT_A ? 0x8E : key == LETTER_ESZETT ? 0xE1
                : key == KEY_ERASE ? '<' : key == KEY_CLEAR ? 'X' : key;
            const u8 *glyph = font + letter * FONT_HEIGHT;
            for (unsigned yy = 0; yy < FONT_HEIGHT; ++yy)
                for (unsigned xx = 0; xx < FONT_WIDTH; ++xx)
                    if (glyph[yy] & (0x80u >> xx))
                        pixel(base, stride, bpp, x + 10 + xx, y + 8 + yy, true);
        }
    }
    if (confirming_force || name_editing()) touch_button(base, stride, bpp, 14, 153, 80, 25, "LEER");
    if (confirming_force ? !strcmp(force_input, force_phrase) :
        name_editing() || archive_search_open() || target_selectable())
        touch_button(base, stride, bpp, 218, 153, 82, 25, "OK");
    else line_at(base, stride, bpp, 253, 160, "OK");
    svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 304 * stride);
}

struct MenuHelp { const char *first; const char *second; };

static struct MenuHelp current_help(void)
{
    if (viewing_statistics)
        return (struct MenuHelp){"L/R oder Links/Rechts: Seite   B: Zur\201ck",
            statistics_page == 0 ? "Alle Begegnungen, auch bei Z\204hlpause." :
            statistics_page == 1 ? "Die Rekorde beziehen sich auf das Archiv." :
            statistics_page == 2 ? "Der Schnitt z\204hlt nur abgeschlossene Jagden." :
            "Hoch/Runter: Ger\204t   A: Archiv\nLetzter Fund nach Datum und Uhrzeit."};
    if (target_error && counter_battle_active())
        return (struct MenuHelp){"Warte auf das Ende der Fangsequenz.", "Pruefe bei einem Fehler die SD-Karte."};
    if (confirming_switch && battle_switch)
        return (struct MenuHelp){"Der Kampf l\204uft weiter. Bei SOS z\204hlt",
                                 "der erste Rufer nie als Begegnung."};
    if (confirming_switch)
        return (struct MenuHelp){"Der Fang ist noch nicht im Archiv.", "Waehle, wie du die neue Hunt starten willst."};
    if (confirming_abort)
        return (struct MenuHelp){abort_delete ? "Loescht Ziel und gespeicherte Jagdstaende." : "Die Hunt bleibt in der Kurzliste erhalten.",
                                 ""};
    if (viewing_ap)
        return (struct MenuHelp){ap_row ? "Es ert\224nt bei 1 AP des Gegners ein Warnton." : "Warnt bei insgesamt nur noch 1 AP.",
                                 "Die Einstellung bleibt nach Softreset erhalten."};
    if (viewing_multihunt)
        return (struct MenuHelp){"6 Ger\204te, von links nach rechts 1-6.",
            "Runde 1: Versuche 1-6. Runde 2: 7-12.\nRunde 10, Ger\204t 3: Versuch 57."};
    if (viewing_advanced) {
        if (advanced_item == ADV_REBOOT)
            return (struct MenuHelp){"Startet die Konsole vollst\204ndig neu.",
                "Speichere vorher im Spiel. Der Shinyhelfer\nsichert nur seine eigenen Daten."};
        if (advanced_item == ADV_MULTI)
            return (struct MenuHelp){"Einstellungen fuer mehrere Geraete.", "Zaehlmodus und Geraetenummer festlegen."};
        if (advanced_item == ADV_RESET_KEY)
            return (struct MenuHelp){"Legt die Einzeltaste fuer Softreset fest.", "Hoch + B bleibt fuer das Menue reserviert."};
        if (advanced_item == ADV_REMAP)
            return (struct MenuHelp){"AN belegt die gewaehlte Taste mit Softreset.", "Zum Reset die Taste kurz druecken und loslassen."};
        if (advanced_item == ADV_RESET_GUARD)
            return (struct MenuHelp){"Schuetzt Einzeltaste und L+R+START/SELECT.", "Fragt bei einem Shiny oder in einer\nSOS-Kette ab Stand 1 nach."};
        if (advanced_item == ADV_STRUGGLE)
            return (struct MenuHelp){"Warnt bei gegnerischem Verzweifler.", "Y: Erweiterter Verzweifler-Warner."};
        if (advanced_item == ADV_POPUP)
            return (struct MenuHelp){"Zeigt einen Shiny-Hinweis vor der Animation.", "Gilt fuer wilde Gegner und SOS-Helfer.\nBleibt nach Softreset gespeichert."};
        if (advanced_item == ADV_SOUND)
            return (struct MenuHelp){"Spielt den Glitzerton zusaetzlich frueher ab.", "Der regulaere Glitzerton bleibt erhalten.\nBleibt nach Softreset gespeichert."};
        return (struct MenuHelp){"Testmodus fuer neue Begegnungen.", "Erzwingt Shinys auf getesteten Pfaden."};
    }
    if (confirming_find)
        return (struct MenuHelp){"Speichert den Fund im Archiv.", "Bei erkanntem Fang gelten die Fangdaten."};
    if (viewing_archive) {
        if (archive_action == ARCHIVE_REACTIVATE ||
            (archive_action == ARCHIVE_ACTIONS && archive_option == ARCHIVE_RESUME))
            return (struct MenuHelp){"Verschiebt die Jagd in die Kurzliste.", "Der Begegnungsstand bleibt erhalten."};
        if (archive_action == ARCHIVE_EDIT)
            return archive_option == ARCHIVE_TIME
                ? (struct MenuHelp){"Datum und Uhrzeit einzeln bearbeiten.", "X: Datum, Y: Uhrzeit ein- oder ausblenden."}
                : (struct MenuHelp){"Korrigiert nur die Zahl dieses Funds.", "X wechselt zwischen Zahl und unbekannt."};
        if (archive_action == ARCHIVE_ACTIONS && archive_option == ARCHIVE_TIME)
            return (struct MenuHelp){"Datum und Uhrzeit des Funds bearbeiten.", "Beide Angaben sind optional."};
        if (archive_action == ARCHIVE_ACTIONS && archive_option == ARCHIVE_PHASE)
            return (struct MenuHelp){"Phasennummer dieses Funds \204ndern.", "Die laufende Jagd bleibt unver\204ndert."};
        if (archive_action == ARCHIVE_DELETE || (archive_action == ARCHIVE_ACTIONS && archive_option == ARCHIVE_REMOVE))
            return (struct MenuHelp){"Entfernt nur den angezeigten Fund.", ""};
        if (archive_action == ARCHIVE_ACTIONS && archive_option == ARCHIVE_MULTI)
            return (struct MenuHelp){"Korrigiert die Multi-Begegnungen.", "Der regulaere Begegnungsstand bleibt gleich."};
        if (archive_action == ARCHIVE_ACTIONS && archive_option == ARCHIVE_EXPORT)
            return (struct MenuHelp){"Archive mehrerer Geraete zusammenfuehren.", "Vergib eindeutige Exportnamen, z. B. den\nNamen deines Geraets."};
        if (archive_action == ARCHIVE_ACTIONS && archive_option == ARCHIVE_IMPORT)
            return (struct MenuHelp){"TXT-Archive aus dem Ordner Import vereinen.", "Gleiche Fund-IDs werden uebersprungen."};
        if (archive_action == ARCHIVE_ACTIONS && archive_option == ARCHIVE_DEVICE)
            return (struct MenuHelp){"Benennt dieses Geraet fuer kuenftige Funde.", "Unabhaengig von der Multihunt-Geraetenummer."};
        if (archive_action == ARCHIVE_ACTIONS)
            return (struct MenuHelp){archive_option == ARCHIVE_BALLS
                ? "Aendert die Ballzahl dieses Funds." : "Aendert die Begegnungszahl dieses Funds.",
                "Der laufende Zaehler bleibt gleich."};
        return (struct MenuHelp){"", ""};
    }
    if (viewing_recent) {
        if (recent_action == RECENT_DELETE || (recent_action == RECENT_OPTIONS && recent_option == RECENT_REMOVE))
            return (struct MenuHelp){"Loescht die Jagd aus der Kurzliste.", "Der gespeicherte Begegnungsstand entfaellt."};
        if (recent_option == RECENT_MULTI && recent_action != RECENT_BROWSE)
            return (struct MenuHelp){"Korrigiert die Multi-Begegnungen.", ""};
        if (recent_action == RECENT_EDIT || (recent_action == RECENT_OPTIONS && recent_option == RECENT_ENCOUNTERS))
            return (struct MenuHelp){"Aendert den gespeicherten Begegnungsstand.", ""};
        if (recent_action == RECENT_OPTIONS)
            return (struct MenuHelp){"Setzt die Jagd mit ihrem Stand fort.", "Die aktuelle Jagd wird gewechselt."};
        return (struct MenuHelp){"Gespeicherte offene Jagden.", ""};
    }
    if ((choosing_counter || editing_counter) && editable_counter == EDIT_SOS_CHAIN)
        return (struct MenuHelp){"Aendert die SOS-Kette im laufenden Kampf.", "Am Kampfende wird die Kette auf 0 gesetzt."};
    if (choosing_counter)
        return (struct MenuHelp){"Waehle den Zaehler zum Bearbeiten.", "Die Zaehler lassen sich einzeln anpassen."};
    if (confirming_auto)
        return (struct MenuHelp){"Auto-Ziel parkt die laufende Jagd.", "Die bisherigen Staende bleiben erhalten."};
    if (choosing_target) {
        if (target_page == TARGET_ROOT) {
            switch (target_group) {
            case TARGET_RECENT: return (struct MenuHelp){"Bis zu sechs zuletzt verwendete Ziele.",
                "Die Begegnungsstaende bleiben erhalten."};
            case TARGET_SOS: return (struct MenuHelp){"Zaehlt ausgewaehlte SOS-Helfer.",
                "Der erste Rufer erhoeht den Zaehler nicht."};
            case TARGET_WILD: return (struct MenuHelp){"Zaehlt auch normale Ultrapforten-Pokemon.",
                "Jeder Wildkampf zaehlt einmal."};
            case TARGET_STATIC: return (struct MenuHelp){"Achtung: Alpha-Version, noch ungetestet.",
                "Starter, Static und Geschenkzaehlung."};
            case TARGET_WARP: return (struct MenuHelp){"Ultrabestien und Legenden aus Ultrapforten.",
                "Jede Gruppe hat ihr eigenes Auto-Ziel."};
            }
        }
        if (target_page == TARGET_STATIC_MENU) {
            if (target_submenu == STATIC_STARTER)
                return (struct MenuHelp){"Bauz, Flamiau oder Robball waehlen.", "Zaehlt die Uebergabe des Starters."};
            if (target_submenu == STATIC_GIFT)
                return (struct MenuHelp){"Waehle ein Geschenk.", "Zaehlt die Uebergabe des Ziels."};
            return (struct MenuHelp){"Feste Fangbegegnung manuell auswaehlen.", "Shiny-Sperren sind beim Ziel vermerkt."};
        }
        if (target_page == TARGET_WARP_MENU)
            return (struct MenuHelp){target_submenu ? "Zaehlt Ultrapforten-Legenden." : "Zaehlt Ultrapforten-Ultrabestien.",
                "Auto-Ziel oder manuelle Auswahl."};
        if (choosing_species && (menu_method == HUNT_LEGEND || menu_method == HUNT_BEAST) &&
            draft_target < search_count && !hunt_warp_available(search_matches[draft_target]))
            return (struct MenuHelp){ultra_sun ? "Nur in Ultra Mond verfuegbar." : "Nur in Ultra Sonne verfuegbar.",
                "Dieses Pokemon kann hier nicht gewaehlt werden."};
        if (menu_method == HUNT_STATIC) {
            if (choosing_species && draft_target < search_count && (search_matches[draft_target] & 1023u) == 767u)
                return (struct MenuHelp){"Reissaus: Ein wildes Reisslaus flieht, wenn", "seine KP von ueber der Haelfte auf die\nHaelfte oder weniger sinken."};
            return (struct MenuHelp){"Waehle die geplante feste Begegnung.", "Der Zaehler steigt bei der gewaehlten Art."};
        }
        if (location_method() && target_choice == CHOICE_LOCATION)
            return (struct MenuHelp){menu_method == HUNT_SOS ? "Zeigt Helfer und ihre moeglichen Rufer." :
                "Zeigt regulaere Gras- und Hoehlenbegegnungen.", ""};
        if (menu_method == HUNT_GIFT)
            return (struct MenuHelp){target_submenu == STATIC_STARTER ? "Waehle deinen Starter." :
                "Waehle ein Geschenk.", ""};
        if (target_choice == CHOICE_AUTO && !choosing_species)
            return (struct MenuHelp){menu_method == HUNT_WILD ? "Uebernimmt den naechsten Wildgegner." :
                menu_method == HUNT_SOS ? "Uebernimmt den naechsten SOS-Helfer." :
                menu_method == HUNT_BEAST ? "Uebernimmt die naechste Ultrabestie." : "Uebernimmt die naechste Legende.", "Nach einem Treffer geht Auto-Ziel auf AUS."};
        return (struct MenuHelp){"Waehle das Pokemon fuer die Jagd.", table_target_selection()
            ? "" : "Die Namenssuche zeigt auch Fundhinweise."};
    }
    if (editing_counter)
        return (struct MenuHelp){"Korrigiert den aktiven Zaehler.", ""};
    if (viewing_hunt_options) {
        if (hunt_option == OPTION_COUNTER)
            return (struct MenuHelp){"Korrigiert die Zaehler der aktiven Jagd.", ""};
        if (hunt_option == OPTION_SHARED)
            return (struct MenuHelp){"Auf allen anderen Geraeten denselben Stand", "unter Aktuelle Hunt > Optionen > Gemeinsamen\nStand uebernehmen eingeben."};
        if (hunt_option == OPTION_COUNTING)
            return (struct MenuHelp){"Pausiert Begegnungen, Baelle und SOS-Kette.", "Die bisherigen Staende bleiben erhalten."};
        return (struct MenuHelp){"Hunt in Kurzliste verschieben oder loeschen.",
            "Beim Verschieben bleibt der Stand erhalten."};
    }
    switch (selected_item) {
    case MENU_SOUND:
        return (struct MenuHelp){"Schaltet die Spielgeraeusche stumm.", "Der originale Shiny-Ton bleibt hoerbar."};
    case MENU_ADVANCED:
        return (struct MenuHelp){"Hinweise, Testmodus und Softreset einstellen.", "Frueher Ton und Popup bleiben bei allen\nJagden nach Softreset gespeichert."};
    case MENU_TARGET:
        return (struct MenuHelp){"Waehle Methode und Ziel-Pokemon.", "Jede Jagd hat ihren eigenen Stand."};
    case MENU_OPTIONS:
        return (struct MenuHelp){"Optionen fuer die aktuelle Hunt.", "Zaehler bearbeiten, pausieren oder abbrechen."};
    case MENU_FOUND:
        return (struct MenuHelp){"Tr\204gt das Pok\202mon der aktuellen Hunt",
            "in das Archiv ein."};
    case MENU_STATISTICS:
        return (struct MenuHelp){"Wertet alle Funde beider Editionen aus.",
            "Der laufende Z\204hler gilt f\201r dieses Ger\204t."};
    case MENU_ARCHIVE:
        return (struct MenuHelp){"Zeigt deine Funde und ihre Staende.", "Eintraege bearbeiten oder als TXT exportieren."};
    }
    return (struct MenuHelp){ "", "" };
}

static void draw_multi_keypad(u8 *base, u32 stride, u32 bpp)
{
    if (!base) return;
    static const char *const labels[] = {"1", "2", "3", "4", "5", "6",
                                        "7", "8", "9", "LEEREN", "0", "RUECK"};
    for (unsigned x = 56; x < 264; ++x)
        for (unsigned y = 16; y < 230; ++y)
            pixel(base, stride, bpp, x, y, x == 56 || x == 263 || y == 16 || y == 229);
    char value[24];
    snprintf(value, sizeof value, "STAND: %lu", (unsigned long)multi_draft);
    line_at(base, stride, bpp, 68, 23, value);
    for (unsigned i = 0; i < sizeof labels / sizeof labels[0]; ++i) {
        const unsigned x = 58 + i % 3 * 68;
        const unsigned y = 38 + i / 3 * 38;
        for (unsigned dx = 0; dx < 64; ++dx)
            for (unsigned dy = 0; dy < 34; ++dy)
                pixel(base, stride, bpp, x + dx, y + dy,
                      dx == 0 || dy == 0 || dx == 63 || dy == 33);
        const char *label = labels[i];
        line_at(base, stride, bpp, x + (64 - strlen(label) * FONT_WIDTH) / 2, y + 13, label);
    }
    for (unsigned x = 58; x < 262; ++x)
        for (unsigned y = 190; y < 224; ++y)
            pixel(base, stride, bpp, x, y, x == 58 || x == 261 || y == 190 || y == 223);
    line_at(base, stride, bpp, 160 - FONT_WIDTH, 202, "OK");
    svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 56 * stride, 208 * stride);
}

static void draw_archive_touch(u8 *base, u32 stride, u32 bpp)
{
    if (!base) return;
    for (unsigned x = 8; x < 312; ++x)
        for (unsigned y = 5; y < 235; ++y)
            pixel(base, stride, bpp, x, y, false);
    touch_button(base, stride, bpp, 75, 5, 170, 26, archive_both ? "BEIDE EDITIONEN" :
                 ultra_sun ? "NUR US" : "NUR UM");
    if (archive_keyboard_visible) {
        draw_keyboard(base, stride, bpp, archive_query);
    } else {
        char device_label[40];
        snprintf(device_label, sizeof device_label, "GERAET: %s", !device_filter ? "ALLE" :
                 selected_device[0] ? selected_device : "OHNE NAMEN");
        touch_button(base, stride, bpp, 10, 40, 38, 32, "<");
        touch_button(base, stride, bpp, 51, 40, 218, 32, device_label);
        touch_button(base, stride, bpp, 272, 40, 38, 32, ">");
        if (archive_matches && !archive_error && !visible_find.zone && hunt_method(visible_find.target) == HUNT_STATIC) {
            line(base, stride, bpp, 85, static_hunt_location(visible_find.target));
        }
        touch_button(base, stride, bpp, 75, 100, 170, 26, "FILTER ZURUECKSETZEN");
        if (archive_query[0]) {
            char label[40];
            snprintf(label, sizeof label, "SUCHE: %s", archive_query);
            touch_button(base, stride, bpp, 10, 129, 163, 28, label);
            snprintf(label, sizeof label, "%lu TREFFER", (unsigned long)archive_matches);
            right_text(base, stride, bpp, 306, 138, label);
        }
    }
    char filter[32];
    snprintf(filter, sizeof filter, "L/R: %s", archive_filter_labels[archive_filter]);
    line(base, stride, bpp, 185, filter);
    right_text(base, stride, bpp, 306, 185, archive_phases_only ? "X: PHASEN AN" : "X: PHASEN AUS");
    line(base, stride, bpp, 201, "HOCH/RUNTER: BL\216TTERN");
    right_text(base, stride, bpp, 306, 201, "A: OPTIONEN");
    line(base, stride, bpp, 217, archive_keyboard_visible ? "Y: TASTATUR AUSBLENDEN" : "Y: TASTATUR EINBLENDEN");
    right_text(base, stride, bpp, 306, 217, "B: ZU");
    svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 304 * stride);
}

static void draw_help(u8 *base, u32 stride, u32 bpp)
{
    if (!base) return;
    const struct MenuHelp help = current_help();
    for (unsigned x = 8; x < 312; ++x)
        for (unsigned y = 180; y < 233; ++y)
            pixel(base, stride, bpp, x, y, x == 8 || x == 311 || y == 180 || y == 232);
    line(base, stride, bpp, 187, help.first);
    char middle[49] = {0};
    unsigned length = 0;
    while (help.second[length] && help.second[length] != '\n' && length < sizeof middle - 1) {
        middle[length] = help.second[length];
        ++length;
    }
    line(base, stride, bpp, 201, middle);
    if (help.second[length] == '\n') line(base, stride, bpp, 215, help.second + length + 1);
    svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 304 * stride);
}

static void draw_shiny_popup(u8 *base, u32 stride, u32 bpp)
{
    if (!base) return;
    char name_buffer[32];
    for (unsigned x = 8; x < 207; ++x)
        for (unsigned y = 8; y < 46; ++y)
            pixel(base, stride, bpp, x, y, x == 8 || x == 206 || y == 8 || y == 45);
    line(base, stride, bpp, 14, "SHINY ERKANNT");
    line(base, stride, bpp, 28, hunt_name(popup_key, name_buffer));
    svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 199 * stride);
}

static void draw_struggle_warning(u8 *base, u32 stride, u32 bpp)
{
    if (!base) return;
    for (u32 x = 8; x < 312; ++x)
        for (u32 y = 93; y < 231; ++y)
            pixel(base, stride, bpp, x, y, x == 8 || x == 311 || y == 93 || y == 230);
    const bool ap = !atomic_load(&struggle_warnings);
    line(base, stride, bpp, 103, ap ? "ACHTUNG: NUR NOCH 1 AP!" : "ACHTUNG: VERZWEIFLER!");
    if (ap) {
        struct ApWarning warning = {0};
        LightLock_Lock(&pp_lock);
        if (atomic_load(&ap_warnings)) warning = ap_queue[ap_head];
        LightLock_Unlock(&pp_lock);
        char name[32], text[48];
        const char *label = warning.key ? hunt_name(warning.key, name) : "DAS GEGNERISCHE POKEMON";
        if (warning.same_kind) {
            snprintf(text, sizeof text, "EINES DER BEIDEN %s", label);
            label = text;
        }
        line(base, stride, bpp, 120, label);
        line(base, stride, bpp, 133, "HAT INSGESAMT NUR NOCH 1 AP.");
    } else {
        line(base, stride, bpp, 120, "DAS GEGNERISCHE POKEMON SETZT");
        line(base, stride, bpp, 133, "VERZWEIFLER EIN.");
    }
    line(base, stride, bpp, 149, "GEFAHR DURCH RUECKSTOSS!");
    for (u32 x = 119; x < 201; ++x)
        for (u32 y = 167; y < 220; ++y)
            if (x == 119 || x == 200 || y == 167 || y == 219)
                pixel(base, stride, bpp, x, y, true);
    line(base + 140 * stride, stride, bpp, 188, "OK");
    line(base, stride, bpp, 199, "X: OK");
    svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 304 * stride);
}

static void draw_force_confirmation(u8 *base, u32 stride, u32 bpp)
{
    if (!base) return;
    draw_keyboard(base, stride, bpp, force_input);
    for (unsigned x = 8; x < 312; ++x)
        for (unsigned y = 8; y < 33; ++y)
            pixel(base, stride, bpp, x, y, x == 8 || x == 311 || y == 8);
    line(base, stride, bpp, 14, "TIPPE: ICH BIN EIN CHEATER");
    line(base, stride, bpp, 187, "ALLE NEUEN BEGEGNUNGEN WERDEN SHINY SEIN.");
    line(base, stride, bpp, 202, "NUR FUER TESTZWECKE.");
    line(base, stride, bpp, 217, "OK: AKTIVIEREN   B: ABBRECHEN");
    svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 304 * stride);
}

static void draw_reset_confirmation(u8 *base, u32 stride, u32 bpp)
{
    if (!base) return;
    for (u32 x = 8; x < 312; ++x)
        for (u32 y = 93; y < 231; ++y)
            pixel(base, stride, bpp, x, y, x == 8 || x == 311 || y == 93 || y == 230);
    if (atomic_load(&enemy_shiny)) line(base, stride, bpp, 108, "SHINY IM KAMPF!");
    else draw_count(base, stride, bpp, 108, "SOS-KETTE: ", counter_protected_sos_chain());
    line(base, stride, bpp, 128, "SOFTRESET WIRKLICH AUSLOESEN?");
    line(base + 45 * stride, stride, bpp, 185, "[ JA ]");
    line(base + 185 * stride, stride, bpp, 185, "[ NEIN ]");
    svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 304 * stride);
}

static void draw_congratulations(u8 *base, u32 stride, u32 bpp)
{
    if (!base) return;
    char name[32];
    for (u32 x = 8; x < 312; ++x)
        for (u32 y = 124; y < 172; ++y)
            pixel(base, stride, bpp, x, y, x == 8 || x == 311 || y == 124 || y == 171);
    line(base, stride, bpp, 131, "GLUECKWUNSCH ZUM SHINY-FUND!");
    line(base, stride, bpp, 149, hunt_name(congratulated_target, name));
    svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 304 * stride);
}

static void draw_extra_confirmation(u8 *base, u32 stride, u32 bpp)
{
    if (!base) return;
    char name[32];
    for (u32 x = 8; x < 312; ++x)
        for (u32 y = 93; y < 231; ++y)
            pixel(base, stride, bpp, x, y, x == 8 || x == 311 || y == 93 || y == 230);
    if (choosing_static || (extra_flags & EXTRA_DITTO)) {
        line(base, stride, bpp, 105, "WELCHES DITTO IN KONIKONI?");
        for (unsigned i = 0; i < 4; ++i) {
            char label[12];
            snprintf(label, sizeof label, "DITTO %u", i + 2);
            touch_button(base, stride, bpp, 32 + (i % 2) * 128, 130 + (i / 2) * 40, 124, 36, label);
        }
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 304 * stride);
        return;
    }
    if (extra_flags & EXTRA_ROLE) {
        line(base, stride, bpp, 102, "WELCHES SHINY HAST DU GEFANGEN?");
        line(base, stride, bpp, 122, hunt_name(pending_extra.target, name));
        line(base, stride, bpp, 145, "ROLLE BEIM ERSCHEINEN WAEHLEN");
        line(base + 28 * stride, stride, bpp, 185, "[ ERSTER RUFER ]");
        line(base + 182 * stride, stride, bpp, 185, "[ HELFER ]");
        svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 304 * stride);
        return;
    }
    if (pending_extra.random) {
        char label[52];
        snprintf(label, sizeof label, "SHINY-%s GEFANGEN", hunt_name(pending_extra.target, name));
        line(base, stride, bpp, 108, label);
        line(base, stride, bpp, 133, "ALS ZUFALLSFUND INS ARCHIV");
        line(base, stride, bpp, 146, "UEBERNEHMEN?");
    } else {
        line(base, stride, bpp, 102, "SOLL DAS PHASEN-SHINY INS ARCHIV");
        line(base, stride, bpp, 114, "UEBERNOMMEN WERDEN?");
        line(base, stride, bpp, 132, hunt_name(pending_extra.target, name));
        draw_count(base, stride, bpp, 148, "PHASE ", pending_extra.phase);
    }
    line(base + 45 * stride, stride, bpp, 185, "[ JA ]");
    line(base + 185 * stride, stride, bpp, 185, "[ NEIN ]");
    if (extra_flags & EXTRA_PAUSED) {
        draw_count(base, stride, bpp, 158, "PAUSE: BAELLE LINKS/RECHTS ", pending_extra.balls);
    }
    if (extra_save_error) line(base, stride, bpp, 212, "SD: FUND NICHT GESPEICHERT");
    svcFlushProcessDataCache(CURRENT_PROCESS, (u32)base + 8 * stride, 304 * stride);
}

void draw_menu(u32 screen, u8 *left, u8 *right, u32 stride, u32 format)
{
    if (screen > 1 || !pad_state) return;
    if (screen == 0) {
        static u64 next_main_location_refresh;
        if (svcGetSystemTick() >= next_main_location_refresh) {
            next_main_location_refresh = svcGetSystemTick() + 26824648ULL;
            if (shown) refresh_current_zone();
            else if (!counter_battle_active()) sample_field_zone();
        }
        if (!input_hook_available) handle_menu_input(*pad_state);
        if (shown && reboot_state == REBOOT_PENDING && !*pad_state &&
            !atomic_load(&extra_prompt) && !choosing_static && !struggle_warning_active())
            perform_reboot();
        update_music(atomic_load_explicit(&shiny_sound_only, memory_order_relaxed));
        poll_enemy_pp();
        update_early_shiny();
    }
    const bool popup = screen == 0 && popup_key && svcGetSystemTick() < popup_deadline;
    const bool warning = screen == 1 && struggle_warning_active();
    const bool reset_modal = screen == 1 && atomic_load(&confirming_reset);
    const bool congratulations = screen == 1 && congratulations_active();
    const bool extra_modal = screen == 1 && (atomic_load(&extra_prompt) || choosing_static);
    if (!shown && !popup && !warning && !reset_modal && !congratulations && !extra_modal) return;

    const u32 type = format & 7;
    const u32 bpp = type == 1 ? 3 : 2;
    if (type < 1 || type > 4 || stride < bpp * 240 || stride > 4096) return;
    if (screen == 1) {
        if (reset_modal) draw_reset_confirmation(left, stride, bpp);
        else if (extra_modal) draw_extra_confirmation(left, stride, bpp);
        else if (warning) draw_struggle_warning(left, stride, bpp);
        else if (confirming_force) draw_force_confirmation(left, stride, bpp);
        else if (shown && confirming_multi) draw_multi_keypad(left, stride, bpp);
        else if (congratulations) draw_congratulations(left, stride, bpp);
        else if (name_editing())
            draw_keyboard(left, stride, bpp, file_name);
        else if (shown && viewing_archive && archive_action == ARCHIVE_BROWSE)
            draw_archive_touch(left, stride, bpp);
        else if (!confirming_switch && choosing_target && choosing_species && !choosing_local && !choosing_gender &&
                 !table_target_selection())
            draw_keyboard(left, stride, bpp, search_query);
        else if (shown) draw_help(left, stride, bpp);
        return;
    }
    if (shown) {
        panel(left, stride, bpp);
        if (right != left) panel(right, stride, bpp);
    } else {
        draw_shiny_popup(left, stride, bpp);
        if (right != left) draw_shiny_popup(right, stride, bpp);
    }
}

int movie_audio_frame(const u32 *decoder, u8 **pcm, u32 *size)
{
    if (!decoder) return 0;
    *pcm = (u8 *)decoder[4];
    *size = decoder[6];
    if (atomic_load_explicit(&shiny_sound_only, memory_order_relaxed)
        && *pcm && *size <= decoder[5] && *size <= 0x20000u) {
        volatile u8 *samples = *pcm;
        for (u32 i = 0; i < *size; ++i) samples[i] = 0;
    }
    return 1;
}

static volatile u32 *writable_code(u32 address, u32 first, u32 second)
{
    const volatile u32 *code = (const volatile u32 *)address;
    if (code[0] != first || code[1] != second) return NULL;
    const u32 physical = code_physical_address(address);
    return physical ? (volatile u32 *)(physical | 0x80000000u) : NULL;
}

int sos_lottery_hook(void *set, void *pokemon, void *rng, u32 type, u32 bonus)
{
    const int result = original_sos_lottery(set, pokemon, rng, type, bonus);
    if (result && pokemon) {
        const u32 species = ((u32 (*)(const void *))GET_SPECIES)(pokemon);
        const u32 form = ((u32 (*)(const void *))GET_FORM)(pokemon);
        struct EncounterIdentity mon = encounter_identity(pokemon, species, form);
        mon.role = ROLE_HELPER;
        mon.shiny = early_shiny_available && ((bool (*)(const void *))IS_SHINY)(pokemon);
        LightLock_Lock(&phase_lock);
        unambiguous_opponent = false;
        const unsigned size = sizeof battle_opponents / sizeof battle_opponents[0];
        battle_opponents[battle_opponent_count++ % size] = mon;
        LightLock_Unlock(&phase_lock);
        counter_observe(HUNT_SOS, species, form, mon.gender);
        observe_early_shiny(&mon);
    }
    return result;
}

static int observed_gift_variant(const void *pokemon, u32 species, u32 form)
{
    if (species != 25 && species != 133) return form ? -1 : GIFT_STANDARD;
    if (species == 25 && form == 7) return GIFT_PARTNER_CAP;
    if (!identity_available || form) return -1;

    void *accessor = *(void *const *)((const u8 *)pokemon + 12);
    if (!accessor) return -1;
    ((void (*)(void *))0x0032258cu)(accessor);
    const u8 *block = ((const u8 *(*)(void *, u32))PK_ACCESSOR)(accessor, 1);
    int variant = -1;
    if (block && species == 133 && (block[0x37] & 0x40)) variant = GIFT_EGG;
    if (block && species == 25) {
        const unsigned surf = 57;
        for (unsigned offset = 0x1a; offset <= 0x20; offset += 2)
            if ((block[offset] | ((unsigned)block[offset + 1] << 8)) == surf) variant = GIFT_SURF;
    }
    ((void (*)(void *))0x00322514u)(accessor);
    return variant;
}

static void gift_place(void *heap, const void *pokemon, u32 place, u32 space,
                       u32 slot, u32 box, u8 *outcome)
{
    original_gift_place(heap, pokemon, place, space, slot, box, outcome);
    if (!pokemon || !outcome || !outcome[0]) return;
    const u32 species = ((u32 (*)(const void *))GET_SPECIES)(pokemon);
    const u32 form = ((u32 (*)(const void *))GET_FORM)(pokemon);
    struct EncounterIdentity mon = encounter_identity(pokemon, species, form);
    const bool shiny = early_shiny_available && ((bool (*)(const void *))IS_SHINY)(pokemon);
    const u32 active = counter_target();
    LightLock_Lock(&phase_lock);
    const bool gift_transfer = !successful_throw && !counter_battle_active();
    int variant = -1;
    if (gift_transfer && (gift_hunt_key(hunt_key(HUNT_GIFT, species, GIFT_STANDARD)) ||
                          species == 25 || species == 133))
        variant = observed_gift_variant(pokemon, species, form);
    if (variant >= 0 && gift_hunt_key(hunt_key(HUNT_GIFT, species, variant))) {
        mon.form = (u32)variant;
        counter_observe(HUNT_GIFT, species, variant, mon.gender);
        if (hunt_method(active) == HUNT_GIFT && hunt_matches(active, species, variant, mon.gender))
            record_caught_pokemon(&mon, shiny);
    } else if (successful_throw || counter_battle_active()) {
        mon.role = observed_role(&mon);
        if (successful_throw && unambiguous_opponent) mon.role = ROLE_FIRST;
        if (mon.role != ROLE_UNKNOWN || (battle_opponent_count && shiny)) {
            if (successful_throw) record_caught_pokemon(&mon, shiny);
            else {
                // A transfer can precede the capture animation. Retain the
                // role along with the identified opponent until it arrives.
                transferred_opponent = mon;
                transferred_shiny = shiny;
                transfer_observed = true;
            }
        }
    }
    LightLock_Unlock(&phase_lock);
}

static bool supported_sun_code(void)
{
    return location_word(0x004af638u, 0) == 0xe590000cu &&
        location_word(0x004af638u, 4) == 0xeafffa6eu &&
        location_word(0x004adf64u, 0) == 0xe590000cu &&
        location_word(0x004adf64u, 4) == 0xe1a00000u &&
        location_word(0x0043ece0u, 0) == 0xe92d4fffu &&
        location_word(0x0043ece0u, 4) == 0xe24dd00cu &&
        location_word(0x005444b4u, 0) == 0xe3500000u &&
        location_word(0x005444b4u, 4) == 0x0a000004u;
}

static bool supported_moon_code(void)
{
    return location_word(0x004af640u, 0) == 0xe590000cu &&
        location_word(0x004af640u, 4) == 0xeafffa6eu &&
        location_word(0x004adf6cu, 0) == 0xe590000cu &&
        location_word(0x004adf6cu, 4) == 0xe1a00000u &&
        location_word(0x0043ece4u, 0) == 0xe92d4fffu &&
        location_word(0x0043ece4u, 4) == 0xe24dd00cu &&
        location_word(0x005444bcu, 0) == 0xe3500000u &&
        location_word(0x005444bcu, 4) == 0x0a000004u;
}

void plugin_init(void)
{
    if (supported_sun_code()) ultra_sun = true;
    else if (!supported_moon_code()) return;
    resume_write_volume = WRITE_PLAYER_VOLUME + 8;
    resume_sos_lottery = SOS_LOTTERY + 8;
    resume_gift_place = GIFT_PLACE + 8;
    setup_loader_events();
    LightLock_Init(&phase_lock);
    LightLock_Init(&pp_lock);
    identity_available = location_word(0x0032258cu, 0) == 0xe92d4070u &&
        location_word(0x00322514u, 0) == 0xe92d4010u &&
        location_word(PK_ACCESSOR, 0) == 0xe92d4070u;
    gender_getter_available = location_word(GET_GENDER, 0) == 0xe590000cu &&
        location_word(GET_GENDER, 4) == 0xe1a00000u &&
        location_word(GET_GENDER, 8) == 0xe92d4070u &&
        location_word(GET_GENDER, 0x20) == 0xe5d00015u &&
        location_word(GET_GENDER, 0x24) == 0xe1a00e80u &&
        location_word(GET_GENDER, 0x28) == 0xe1a04f20u;
    const volatile u32 *branch = (const volatile u32 *)SHINY_BRANCH_ADDRESS;
    if (*branch == SHINY_BRANCH_ORIGINAL) {
        const u32 physical = code_physical_address(SHINY_BRANCH_ADDRESS);
        if (physical) shiny_branch = (volatile u32 *)(physical | 0x80000000u);
    }
    volatile u32 *present = writable_code(PRESENT_ADDRESS, 0xE92D5FF0, 0xE1A06000);
    volatile u32 *map = writable_code(HID_MAP_ADDRESS, 0x13A02001, 0x03A02003);
    if (!present || !map) return;
    map[1] = (u32)map_hook;
    map[0] = 0xE51FF004;   // ldr pc, [pc, #-4]
    present[1] = (u32)present_hook;
    present[0] = 0xE51FF004;
    volatile u32 *sound = writable_code(0x002ae308, 0xe92d4038, 0xe1a04001);
    if (sound) {
        sound[1] = (u32)start_sound;
        sound[0] = 0xe51ff004;
        audio_available = true;
        atomic_store_explicit(&shiny_sound_only, true, memory_order_relaxed);
    }
    const volatile u32 *read_volume = (const volatile u32 *)READ_PLAYER_VOLUME;
    const volatile u32 *write_volume = (const volatile u32 *)WRITE_PLAYER_VOLUME;
    const volatile u32 *music_config = (const volatile u32 *)EDITION_ADDRESS(0x003bd030u, 0x003bd02cu);
    music_available = audio_available &&
        read_volume[0] == 0xe92d4010 && read_volume[1] == 0xe1a04000 &&
        write_volume[0] == 0xe92d4010 && write_volume[1] == 0xe1a04000 &&
        music_config[0] == MUSIC_PLAYER_KEYS && music_config[1] == AUDIO_MANAGER;
    if (music_available) {
        volatile u32 *music = writable_code(WRITE_PLAYER_VOLUME, 0xe92d4010, 0xe1a04000);
        music_available = music != NULL;
        if (music) {
            music[1] = (u32)write_player_volume;
            music[0] = 0xe51ff004;
        }
    }
    volatile u32 *wild_party = writable_code(WILD_PARTY_READY, 0xe5940590, 0xe5d00018);
    const volatile u32 *get_species = (const volatile u32 *)GET_SPECIES;
    if (wild_party && get_species[0] == 0xe590000c && get_species[1] == 0xeafffa6e) {
        counter_init();
        bool warn = false;
        struggle_settings_error = !load_struggle_warning(&warn);
        atomic_store(&struggle_enabled, warn);
        u32 flags = 0;
        ap_settings_error = !load_ap_warning(&flags);
        if (!ap_settings_error) atomic_store(&ap_flags, flags);
        u32 reset_config = 0;
        reset_settings_error = !load_reset_settings(&reset_config) ||
            (reset_config & 0xffu) >= RESET_KEYS_COUNT ||
            (reset_config & ~(0xffu | RESET_REMAP_FLAG | RESET_GUARD_FLAG));
        if (!reset_settings_error) {
            reset_key_choice = reset_config & 0xffu;
            reset_remap_enabled = reset_key_choice && (reset_config & RESET_REMAP_FLAG);
            reset_guard_enabled = (reset_config & RESET_GUARD_FLAG) != 0;
        }
        u32 saved_alerts = 0;
        alert_storage_error = !load_shiny_alerts(&saved_alerts);
        if (!alert_storage_error) atomic_store(&shiny_alerts, saved_alerts);
        wild_party[1] = (u32)observe_wild_party;
        wild_party[0] = 0xe51ff004;
        encounter_counter_available = true;
    }
    if (encounter_counter_available) {
        volatile u32 *capture = writable_code(0x00375d18u, 0xe59f3044u, 0xe3a01000u);
        volatile u32 *finish = writable_code(0x00398cb0u, 0xe92d41f0u, 0xe1a05000u);
        if (capture) {
            capture[1] = (u32)capture_animation_hook;
            capture[0] = 0xe51ff004u;
            ball_hook_available = true;
        }
        if (finish) {
            finish[1] = (u32)finish_wild_battle_hook;
            finish[0] = 0xe51ff004u;
            battle_finish_available = true;
        }
    }
    volatile u32 *move = writable_code(0x0032633cu, 0xe3a01001u, 0xe92d4010u);
    if (move) {
        move[1] = (u32)move_category_hook;
        move[0] = 0xe51ff004u;
        struggle_hook_available = true;
    }
    volatile u32 *input = writable_code(0x0034eee8u, 0xe1a00004, 0xebfffd0f);
    if (input) {
        input[1] = (u32)game_input_hook;
        input[0] = 0xe51ff004;
        input_hook_available = true;
        if (pending_extra_get(&pending_extra, &extra_flags))
            atomic_store(&extra_prompt, true);
    }
    const volatile u32 *movie_code = (const volatile u32 *)MOVIE_AUDIO;
    if (movie_code[2] == 0xe5903010 && movie_code[4] == 0xe5900018) {
        volatile u32 *movie = writable_code(MOVIE_AUDIO, 0xe3500000, 0x0a000004);
        if (movie) {
            movie[1] = (u32)movie_audio_frame;
            movie[0] = 0xe51ff004;
        }
    }
    volatile u32 *sos = writable_code(SOS_LOTTERY, 0xe92d4fff, 0xe24dd07c);
    if (sos && encounter_counter_available) {
        sos[1] = (u32)sos_lottery_hook;
        sos[0] = 0xe51ff004;
        sos_hook_available = true;
    }
    volatile u32 *gift = writable_code(GIFT_PLACE, 0xe92d4fff, 0xe24dd00c);
    if (gift && encounter_counter_available) {
        gift[1] = (u32)gift_place;
        gift[0] = 0xe51ff004;
        gift_hook_available = true;
    }
    const volatile u32 *rare = (const volatile u32 *)IS_SHINY;
    const volatile u32 *play = (const volatile u32 *)PLAY_SOUND_EFFECT;
    early_shiny_available = encounter_counter_available &&
        rare[0] == 0xe92d4070 && rare[1] == 0xe1a04000;
    early_sound_available = early_shiny_available && audio_available &&
        play[0] == 0xe92d4fff && play[1] == 0xe24dd004 &&
        *(const volatile u32 *)0x005fe934u == 0x01000238u;
    invalidate_instruction_cache();
}











