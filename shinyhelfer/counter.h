#include <3ds.h>
#include <stdatomic.h>

enum CounterSaveStatus { COUNTER_PENDING, COUNTER_SAVED, COUNTER_LOAD_ERROR, COUNTER_WRITE_ERROR };
void counter_init(void);
bool counter_device_stats(u64 *total, u64 *start);
bool counter_backup_for_restart(void);
void counter_set(u32 value);
u32 counter_get(void);
enum CounterSaveStatus counter_status(void);
struct HuntTarget { u32 species; const char *name; };
extern const struct HuntTarget hunt_targets[];
extern const unsigned hunt_target_count;
enum HuntGender { GENDER_UNKNOWN, GENDER_MALE, GENDER_FEMALE, GENDERLESS };
enum HuntMethod { HUNT_LEGEND, HUNT_SOS, HUNT_GIFT, HUNT_WILD, HUNT_STATIC, HUNT_BEAST };
#define HUNT_SPECIES_MAX 807u
#define HUNT_SOS_VARIANTS 18u

// Gift variants are stored in the target key, separately from wild forms.
enum GiftVariant { GIFT_STANDARD, GIFT_SURF, GIFT_PARTNER_CAP, GIFT_EGG };
const char *gift_hunt_name(u32 target);
bool gift_hunt_key(u32 target);
bool gift_is_starter(u32 target);

enum HuntGender hunt_gender(u32 key);
u32 hunt_with_gender(u32 key, enum HuntGender gender);
bool hunt_gender_choice(u32 key);
bool hunt_matches(u32 key, u32 species, u32 form, enum HuntGender gender);
const char *hunt_gender_name(enum HuntGender gender);
#define PHASE_MAX 0xffffffu
bool counter_can_edit_phases(void);
bool counter_set_phases(u32 value);
u32 counter_phase_count(void);
u32 counter_add_phase(u32 target);
u32 hunt_key(enum HuntMethod method, u32 species, u32 form);
enum HuntMethod hunt_method(u32 key);
const char *hunt_method_name(enum HuntMethod method);
const char *hunt_target_category(u32 key);
const char *hunt_name(u32 key, char *buffer);
u32 hunt_list_key(enum HuntMethod method, unsigned index);
u32 hunt_warp_list_key(enum HuntMethod method, unsigned index);
bool hunt_warp_available(u32 key);
unsigned hunt_list_count(enum HuntMethod method);
u32 counter_target(void);
bool counter_select(u32 key);
bool counter_abort(void);
bool counter_edit_recent(u32 key, u32 encounters);
bool counter_remove_recent(u32 key);
const char *static_hunt_location(u32 key);
bool static_hunt_shiny_locked(u32 key);
void counter_observe(enum HuntMethod method, u32 species, u32 form, enum HuntGender gender);

bool counter_auto_target(enum HuntMethod method);
bool counter_auto_target_error(void);
bool counter_toggle_auto_target(enum HuntMethod method, u32 expected_target, u32 expected_displaced);

#define BALL_COUNT_MAX 16383u
#define RECENT_HUNT_LIMIT 6u
bool counting_enabled(void);
bool counter_toggle_counting(void);
u32 counter_balls(void);
u32 counter_sos_chain(void);
bool counter_can_edit_sos_chain(void);
bool counter_set_sos_chain(u32 value);
u32 counter_protected_sos_chain(void);
bool counter_set_balls(u32 value);
bool counter_ball_thrown(bool caught);
void counter_confirm_caught_target(u32 target, enum HuntGender gender, bool gift, bool shiny, u32 zone);
bool counter_pending_shiny(void);
struct ShinyFind;
bool counter_pending_find(struct ShinyFind *find);
const char *find_location_name(u32 edition, u32 zone);
bool counter_catch_save_failed(void);
void counter_finish_battle(void);
bool counter_battle_active(void);
void counter_begin_battle(void);
struct BattleChange {
    u32 previous, target, added, chain, balls, displaced, events;
    bool uncertain, paused, caught;
};
struct BattleChange counter_preview_battle(u32 target, enum HuntMethod method);
bool counter_commit_battle(const struct BattleChange *preview, enum HuntMethod method, bool remove_previous);
bool counter_battle_caught(void);
u32 counter_archivable_balls(void);
u32 counter_recent_hunt(unsigned index, u32 *encounters, u32 *multi, bool *has_multi);
struct MultihuntSettings { bool enabled; u8 multiplier; u8 device; };
struct MultihuntSettings multihunt_settings(void);
bool multihunt_configure(struct MultihuntSettings settings);
bool counter_has_multi(void);
u32 counter_multi(void);
u32 counter_display_encounters(void);
u32 counter_multi_round_end(void);
bool counter_multi_rebase(u32 key, struct MultihuntSettings settings, u32 base);
bool counter_edit_multi(u32 key, u32 value);

struct ShinyFind { u32 target; u32 encounters; u32 balls; enum HuntGender gender; u32 phase; bool has_multi; u32 multi; u32 id[4]; u64 time; u32 edition; char device[24]; u32 zone; bool random; u32 unknown; };
enum ArchiveUnknown {
    UNKNOWN_ENCOUNTERS = 1, UNKNOWN_BALLS = 2, UNKNOWN_MULTI = 4,
    UNKNOWN_PHASE = 8, UNKNOWN_DATE = 16, UNKNOWN_CLOCK = 32
};
static inline bool archive_phase(const struct ShinyFind *find)
{
    return find->phase || (find->unknown & UNKNOWN_PHASE);
}
bool archive_update_fields(u32 index, const struct ShinyFind *edited);
bool archive_time_parts(const struct ShinyFind *find, unsigned parts[5]);
bool archive_set_time(struct ShinyFind *find, const unsigned parts[5]);
bool archive_backup_failed(void);
bool archive_random_valid(const struct ShinyFind *find);
bool archive_record_extra(const struct ShinyFind *find, u32 *index);
bool archive_record_find(enum HuntGender gender, u32 *index);
bool archive_find_count(u32 *count);
#define EXPORT_FILENAME_SIZE 33
bool export_hunt_report(const char *name, char filename[EXPORT_FILENAME_SIZE]);
struct ArchiveImport { u32 files, added, duplicates, invalid; char last_bad[64]; };
bool archive_import(bool commit, struct ArchiveImport *summary);
bool archive_device_set(const char *name);
void archive_device_get(char name[24]);
bool archive_date(const struct ShinyFind *find, char out[32]);
bool archive_read_find(u32 index, struct ShinyFind *find);
bool archive_foreign(const struct ShinyFind *find);
bool archive_visit_finds(void (*visit)(u32 index, const struct ShinyFind *find, bool other, void *data),
                         void *data, bool both, bool *other_error);

bool archive_change_find(u32 index, bool remove, u32 encounters, u32 balls, bool edit_multi, u32 multi);
u32 archive_reactivation_displaced(u32 target);
bool archive_reactivate_find(u32 index, const struct ShinyFind *expected, u32 displaced);

bool load_reset_settings(u32 *settings);
bool save_reset_settings(u32 settings);
bool load_struggle_warning(bool *enabled);
bool save_struggle_warning(bool enabled);

bool load_shiny_alerts(u32 *flags);
bool save_shiny_alerts(u32 flags);

bool load_ap_warning(u32 *flags);
bool save_ap_warning(u32 flags);

bool counter_paused_throw(void);
bool counter_pending_paused(void);
bool pending_extra_store(struct ShinyFind *find, u32 flags);
bool pending_extra_get(struct ShinyFind *find, u32 *flags);
bool pending_extra_clear(void);
bool counter_queue_waiting(void);
u32 counter_random_key(u32 species, u32 form, u32 zone);
void counter_observe_field(u32 species, u32 form, enum HuntGender gender, u32 zone, u32 opponents);

bool counter_resolve_catch(const struct ShinyFind *find, bool paused);
void counter_observe_static(u32 key, enum HuntGender gender);
