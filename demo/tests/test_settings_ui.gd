extends ReloadedGutTest

## The settings' pages and rows (addons/libreloaded/settings_ui): a page made of a section of the
## declarations, a row each, the advanced ones under "Advanced"; a value set on a row in effect at
## once and announced, reverted to what the file holds, saved, and back to its default; a row
## depending on another one taking no change while that one is off; a project setting the project
## has not shown at its declared default, and none of no default; the preset row showing the preset
## the settings match, "Custom" of none, and asking for the one chosen

## Settings and presets of the tests' own, declared by the fixture
const FIXTURE: String = "res://tests/fixtures/settings_ui.json"
const PAGE: PackedScene = preload("res://addons/libreloaded/settings_ui/settings_page.tscn")
const PRESET: PackedScene = preload("res://addons/libreloaded/settings_ui/setting_preset.tscn")
const SECTION: String = "tests_settings_ui"
const SWITCH: String = "switch"
const LEVEL: String = "level"
const DISTANCE: String = "distance"
## Project settings the demo has not: of a declared default, and of none
const ELSEWHERE: String = "reloaded/tests/settings_ui_elsewhere"
const ELSEWHERE_DEFAULT: float = 5.0
const UNKNOWN: String = "reloaded/tests/settings_ui_unknown"
const LOW: String = "tests_settings_ui_low"
const HIGH: String = "tests_settings_ui_high"
const LOW_TITLE: String = "Tests low"
const HIGH_LEVEL: int = 2
## The fixture's declared defaults, and the slider's step
const DEFAULT_LEVEL: int = 1
const DEFAULT_DISTANCE: float = 100.0
const DISTANCE_STEP: float = 10.0

var _page: SettingsPage = null


func before_all() -> void:
    var provider: UserSettingsFileProvider = UserSettingsFileProvider.new()
    provider.path = FIXTURE
    UserSettings.provider_add(provider)


func before_each() -> void:
    _page = PAGE.instantiate()
    _page.add_settings(_settings())
    add_child_autofree(_page)
    # what the settings are opened with, as whoever shows them remembers it
    _page.remember_values()


## Nothing a test set stays: in memory or in the file
func after_each() -> void:
    for key: String in [SWITCH, LEVEL, DISTANCE]:
        UserSettings.erase_setting(SECTION, key)
    UserSettings.erase_setting(SettingRow.PROJECT_SETTINGS_SECTION, ELSEWHERE)
    UserSettings.save_config()


func after_all() -> void:
    UserSettings.preset_delete(LOW)
    UserSettings.preset_delete(HIGH)


func test_a_row_of_each_setting_the_advanced_ones_under_advanced() -> void:
    var rows: Array[SettingRow] = _page.get_rows()
    assert_eq(rows.size(), 4, "none of the setting of no default")
    assert_true(rows[0] is SettingToggle, "a switch of a bool")
    assert_true(rows[1] is SettingOption, "a choice of an enum")
    assert_true(rows[2] is SettingSlider, "a slider of a range")
    assert_true(rows[3].advanced, "the advanced one, after the others")
    var items: Array[Control] = _page.get_items()
    assert_eq(items.size(), 4, "the three rows and Advanced, folded")
    assert_false(items[3] is SettingRow, "Advanced after the rows")

    _page.toggle_advanced()

    assert_eq(_page.get_items().size(), 5, "the advanced row unfolded")


func test_a_project_setting_the_project_has_not_shows_its_declared_default() -> void:
    assert_null(_row(UNKNOWN), "no row of no default")
    var elsewhere: SettingRow = _row(ELSEWHERE)
    assert_almost_eq(float(elsewhere.default_value), ELSEWHERE_DEFAULT, 0.001)
    assert_almost_eq(float(elsewhere.get_node("%ValueField").text), ELSEWHERE_DEFAULT, 0.001, "shown")


func test_a_value_set_is_in_effect_at_once_and_announced() -> void:
    watch_signals(_page)

    _row(LEVEL).step_up()

    assert_eq(UserSettings.get_setting(SECTION, LEVEL), HIGH_LEVEL, "in effect")
    assert_true(UserSettings.is_config_changed(), "not saved")
    assert_signal_emitted(_page, "value_set")


func test_a_value_reverted_is_what_the_file_holds() -> void:
    _row(LEVEL).step_up()

    UserSettings.load_config()
    _page.revert()

    assert_eq(int(UserSettings.get_setting(SECTION, LEVEL, DEFAULT_LEVEL)), DEFAULT_LEVEL, "the file's")
    _row(LEVEL).step_down()
    assert_eq(UserSettings.get_setting(SECTION, LEVEL), 0, "stepped from the value shown")


func test_a_value_saved_stays() -> void:
    _row(LEVEL).step_up()

    UserSettings.save_config()
    UserSettings.load_config()

    assert_eq(int(UserSettings.get_setting(SECTION, LEVEL, DEFAULT_LEVEL)), HIGH_LEVEL)


func test_a_value_back_to_its_default() -> void:
    _row(DISTANCE).step_up()
    assert_almost_eq(float(UserSettings.get_setting(SECTION, DISTANCE)), DEFAULT_DISTANCE + DISTANCE_STEP, 0.001)
    assert_true(_page.needs_restart(), "a change waiting for a restart")

    _row(DISTANCE).restore_default()

    assert_almost_eq(float(UserSettings.get_setting(SECTION, DISTANCE, DEFAULT_DISTANCE)), DEFAULT_DISTANCE, 0.001)
    assert_false(_page.needs_restart(), "nothing changed any more")


func test_a_row_depending_on_a_switch_off_takes_no_change() -> void:
    _row(SWITCH).activate()

    assert_eq(UserSettings.get_setting(SECTION, SWITCH), false, "switched off")
    assert_false(_row(LEVEL).available)
    _row(LEVEL).step_up()
    assert_eq(int(UserSettings.get_setting(SECTION, LEVEL, DEFAULT_LEVEL)), DEFAULT_LEVEL, "no change")


func test_the_preset_row_shows_the_preset_matched_and_custom_of_none() -> void:
    var row: SettingPreset = _preset_row()

    UserSettings.preset_set(LOW)

    var options: OptionButton = row.get_node("%Options")
    assert_eq(options.get_item_text(options.selected), LOW_TITLE)

    _row(DISTANCE).step_up()

    assert_eq(options.get_item_text(options.selected), "Custom")


func test_a_preset_chosen_asks_for_it_and_shows_on_the_page() -> void:
    var row: SettingPreset = _preset_row()
    var options: OptionButton = row.get_node("%Options")
    watch_signals(row)

    options.item_selected.emit(UserSettings.preset_list().find(HIGH))

    assert_signal_emitted_with_parameters(row, "preset_chosen", [HIGH])
    UserSettings.preset_set(HIGH)
    _page.revert()
    var level: OptionButton = _row(LEVEL).get_node("%Options")
    assert_eq(level.get_item_id(level.selected), HIGH_LEVEL, "the page shows the preset's value")


func _settings() -> Array:
    for section: Dictionary in UserSettings.get_declarations()["sections"]:
        var settings: Array = section.get("settings", [])
        if settings.any(func(setting: Dictionary) -> bool: return setting.get("section") == SECTION):
            return settings
    return []


func _row(key: String) -> SettingRow:
    for row: SettingRow in _page.get_rows():
        if row.key == key:
            return row
    return null


func _preset_row() -> SettingPreset:
    var row: SettingPreset = PRESET.instantiate()
    row.title = "Preset"
    add_child_autofree(row)
    return row
