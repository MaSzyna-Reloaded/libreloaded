class_name SettingRow
extends PanelContainer

## One setting on a settings page (SettingsPage): its name on the left, its control on the right.
## Its fields are set from the setting's declaration before it enters the tree. What the player
## sets is in effect at once (UserSettings.set_setting()); whoever shows the settings saves it or
## reverts all of it.
##
## Every value is the player's and is saved to UserSettings. A project setting goes into the
## section UserSettings sets onto ProjectSettings when it loads, before any server reads it - so
## what a server reads only at its init takes the new value on the next start.
##
## The row is drawn by the theme of whoever shows it, by type variations: the row itself
## (SettingItem*, below), its name (SettingTitle, SettingTitleCompact), its line (SettingLine) and
## the control of each kind of row (setting_toggle.gd, setting_option.gd, setting_slider.gd). The
## keys are the consumer's as well: it selects a row (set_selected()), puts it into editing
## (set_editing()) and steps its value (step_up(), step_down(), activate()) on keys of its own.

## The player set a value on the control, or took it back to the default - in effect, not saved
signal value_set

enum Store {
    ## A project setting: read from ProjectSettings, saved under its full name
    PROJECT,
    ## A setting of UserSettings' own, in its own section
    USER,
    ## The preset the other settings match (UserSettings.preset_get_current()) - no value of its
    ## own: choosing one sets theirs (SettingPreset)
    PRESET,
}

## UserSettings.hpp PROJECT_SETTINGS_SECTION
const PROJECT_SETTINGS_SECTION: String = "project_settings"
## The project's translations, every language, which ReloadedTranslationServer merges
## (ReloadedTranslationServer.hpp, TRANSLATIONS_SETTING)
const TRANSLATIONS_SETTING: String = "reloaded/locale/translations"
## The store by its name in the declarations
const STORES: Dictionary[String, Store] = {
    "project": Store.PROJECT,
    "user": Store.USER,
}

## Look of the row, by how lit it is
const ITEM_IDLE: StringName = &"SettingItem"
const ITEM_HOVERED: StringName = &"SettingItemHovered"
const ITEM_SELECTED: StringName = &"SettingItemSelected"
const ITEM_EDITING: StringName = &"SettingItemEditing"
## ... and of an advanced row: fainter, a little less padding
const ADVANCED_ITEM_IDLE: StringName = &"SettingItemAdvanced"
const ADVANCED_ITEM_HOVERED: StringName = &"SettingItemAdvancedHovered"
const ADVANCED_ITEM_SELECTED: StringName = &"SettingItemAdvancedSelected"
const ADVANCED_ITEM_EDITING: StringName = &"SettingItemAdvancedEditing"
## The name of an advanced row, smaller than a main one's
const COMPACT_TITLE: StringName = &"SettingTitleCompact"
## Opacity of the name and the control of a row that cannot be changed now
const UNAVAILABLE_ALPHA: float = 0.4

## The setting's name, as a msgid - the label translates it
@export var title: String = ""
var store: Store = Store.PROJECT
## UserSettings section of a USER setting; a PROJECT setting has none of its own
var section: String = ""
## Full name of a PROJECT setting ("reloaded/scenery/lights/distance"), the key of a USER one
var key: String = ""
## What is used when the setting was never set - the value its reader falls back to
var default_value: Variant = null
## The control's range or choices, in the format of a property hint of that kind
var hint_string: String = ""
## The row stands under "Advanced": it and its control are drawn smaller and fainter
var advanced: bool = false
## A change takes effect only after a restart (the declarations' "restart_required")
var restart_required: bool = false
## Rows that have to be on for this one to be changed
var required_rows: Array[SettingRow] = []
## Rows that, while one of them is on, keep this one from being switched on (TAA or MSAA and FXAA)
var excluding_rows: Array[SettingRow] = []
## Rows that, while one of them is on, keep this one from being changed at all (the window's size
## while the window is fullscreen)
var disabling_rows: Array[SettingRow] = []
## The values of the disabling rows that keep this one from being changed (TAA while the upscaling
## is FSR 2.2) - none: any value that is on
var disabling_values: Array = []
## Rows whose availability follows this one's value - the ones requiring it or excluded by it
var affected_rows: Array[SettingRow] = []
## The control takes a change - otherwise it is disabled
var available: bool = true

var _selected: bool = false
var _editing: bool = false
## The value the settings were opened with - a restart is wanted while it differs
var _opened_value: Variant = null
var _hovered: bool = false
## The stored value is being put on the control: the control rounds and clamps it and reports that
## as a change, which is not the player's
var _showing: bool = false

## Every translation the project has, read once by the first search (matches())
static var _translations: Array[Translation] = []


func _ready() -> void:
    %Title.text = title
    if advanced:
        # one line: a name too long is cut, and shown whole under the mouse
        %Title.theme_type_variation = COMPACT_TITLE
        %Title.autowrap_mode = TextServer.AUTOWRAP_OFF
        %Title.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
        %Title.clip_text = true
        %Title.mouse_filter = Control.MOUSE_FILTER_PASS
        _make_compact()
        # after the control was made compact - a slider row moves the name onto its own line - and
        # for the size it has already
        %Title.resized.connect(_on_title_resized)
        _on_title_resized()
    _update_look()
    _showing = true
    _setup()
    _showing = false
    revert()
    update_available()


## The consumer's keyboard is on this row - shown only while its page has the keyboard itself
func set_selected(p_selected: bool) -> void:
    _selected = p_selected
    _update_look()


## Its value is being changed from the keyboard - step_up() and step_down() change it
func set_editing(p_editing: bool) -> void:
    _editing = p_editing
    _update_look()


## From its control to the field its value is typed into and back, while the row is edited - for a
## row that has one (a slider)
func toggle_value_typing() -> void:
    pass


## Whether the row is put into editing to be stepped (a slider, a choice) or does its own thing on
## activate() (a switch)
func is_edited_by_steps() -> bool:
    return true


## The row takes every key itself - it waits for a key of its own
func is_taking_keys() -> bool:
    return false


## Puts the stored value back on the control - after a revert, and whenever the settings open
func revert() -> void:
    _showing = true
    _show(_read())
    _showing = false
    _update_affected_rows()


## What the setting has as the settings are opened - what a change is told from
func remember_value() -> void:
    _opened_value = _read()


## A change of a setting that takes effect after a restart, made since the settings were opened
func needs_restart() -> bool:
    return restart_required and not _read() == _opened_value


## Whether the setting's name holds `text`, case aside, in any language the project has - the one
## shown, English, or another - so a name is found whatever language the player thinks of it in
func matches(text: String) -> bool:
    var needle: String = text.strip_edges().to_lower()
    if not needle or title.to_lower().contains(needle):
        return true
    if not _translations:
        for path: String in ProjectSettings.get_setting(TRANSLATIONS_SETTING):
            var translation: Translation = load(path) as Translation
            if translation:
                _translations.append(translation)
    return _translations.any(
        func(translation: Translation) -> bool:
            return String(translation.get_message(title)).to_lower().contains(needle)
    )


## Whether the setting is on - true, or a choice or a number other than 0
func is_on() -> bool:
    var value: Variant = _read()
    if value is bool:
        return value
    if value is int or value is float:
        return not is_zero_approx(float(value))
    # a value that is not a switch or a number (a size) is never on
    return false


## Whether the setting keeps a row it disables from being changed: it has one of the values given,
## or is on when none is given. Compared by value - a number from the declarations is a float,
## Array.has() tells it from the int stored
func is_disabling(values: Array) -> bool:
    if not values:
        return is_on()
    var value: Variant = _read()
    return values.any(func(disabling: Variant) -> bool: return value == disabling)


## Available while every required row is on and no excluding one is - unless this one is on itself,
## so a setting on together with an excluding one can still be switched off
func update_available() -> void:
    available = (
        required_rows.all(func(row: SettingRow) -> bool: return row.is_on())
        and not disabling_rows.any(
            func(row: SettingRow) -> bool: return row.is_disabling(disabling_values)
        )
        and (is_on() or not excluding_rows.any(func(row: SettingRow) -> bool: return row.is_on()))
    )
    %Title.modulate.a = 1.0 if available else UNAVAILABLE_ALPHA
    _enable_control(available)


## The player's value goes - the project's own, or UserSettings' default, is in effect again
func restore_default() -> void:
    if store == Store.PROJECT:
        UserSettings.erase_setting(PROJECT_SETTINGS_SECTION, key)
    else:
        UserSettings.erase_setting(section, key)
    revert()
    value_set.emit()


## A step up and down of the value, and the row's own action (a switch switched) - what each means
## is the control's own; a row that is not available takes none of them
func step_up() -> void:
    if available:
        _step_up()


func step_down() -> void:
    if available:
        _step_down()


func activate() -> void:
    if available:
        _activate()


func _step_up() -> void:
    pass


func _step_down() -> void:
    pass


func _activate() -> void:
    pass


## The control made from hint_string, before it is shown its first value
func _setup() -> void:
    pass


func _enable_control(_enabled: bool) -> void:
    pass


## The control drawn smaller, for an advanced row
func _make_compact() -> void:
    pass


func _show(_value: Variant) -> void:
    pass


## What the player set on the control, in effect at once. Nothing reaches here while the row is
## built or shown a value - is_node_ready() is true already inside _ready(), so it cannot tell.
func _store(value: Variant) -> void:
    if _showing:
        return
    if store == Store.PROJECT:
        UserSettings.set_setting(PROJECT_SETTINGS_SECTION, key, value)
    else:
        UserSettings.set_setting(section, key, value)
    _update_affected_rows()
    value_set.emit()


func _update_affected_rows() -> void:
    for row: SettingRow in affected_rows:
        row.update_available()


## The whole name under the mouse only while it does not fit
func _on_title_resized() -> void:
    var font: Font = %Title.get_theme_font(&"font")
    # the name as it is shown - translated
    var width: float = font.get_string_size(
        %Title.atr(%Title.text), HORIZONTAL_ALIGNMENT_LEFT, -1, %Title.get_theme_font_size(&"font_size")
    ).x
    %Title.tooltip_text = %Title.text if width > %Title.size.x else ""


func _notification(what: int) -> void:
    if what == NOTIFICATION_MOUSE_ENTER or what == NOTIFICATION_MOUSE_EXIT:
        _hovered = what == NOTIFICATION_MOUSE_ENTER
        _update_look()


func _update_look() -> void:
    if advanced:
        if _editing:
            theme_type_variation = ADVANCED_ITEM_EDITING
        elif _selected:
            theme_type_variation = ADVANCED_ITEM_SELECTED
        else:
            theme_type_variation = ADVANCED_ITEM_HOVERED if _hovered else ADVANCED_ITEM_IDLE
        return
    if _editing:
        theme_type_variation = ITEM_EDITING
    elif _selected:
        theme_type_variation = ITEM_SELECTED
    else:
        theme_type_variation = ITEM_HOVERED if _hovered else ITEM_IDLE


## The value the setting has now
func _read() -> Variant:
    return read_setting(store, section, key, default_value)


## A setting's default value: of a PROJECT setting the project's own value - project.godot's, or the
## one its owner registers it with (UserSettings.get_project_value()) - or its "default" in the
## declarations where the project has none (a setting another project registers), as
## UserSettings.preset_get_current() takes it; of a USER one its "default", so every default is
## written down in one place
static func get_default_value(setting: Dictionary) -> Variant:
    if STORES[setting["store"]] == Store.PROJECT:
        var project_value: Variant = UserSettings.get_project_value(setting["key"])
        return setting.get("default") if project_value == null else project_value
    return setting.get("default")


## The value a setting has now - setting_default when it was never set, of a PROJECT one where the
## project has none either; a PROJECT setting has no section; a PRESET is the name of the preset the
## settings match, none when they match no preset
static func read_setting(
        setting_store: Store, setting_section: String, setting_key: String,
        setting_default: Variant) -> Variant:
    if setting_store == Store.PROJECT:
        return ProjectSettings.get_setting(setting_key, setting_default)
    if setting_store == Store.PRESET:
        return UserSettings.preset_get_current()
    return UserSettings.get_setting(setting_section, setting_key, setting_default)
