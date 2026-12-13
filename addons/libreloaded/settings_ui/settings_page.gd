class_name SettingsPage
extends ScrollContainer

## The settings of one section of the declarations (UserSettings.get_declarations()), one row each
## (SettingRow), and under them the advanced ones folded away under "Advanced", shown only when
## there are any; it opens folded every time it is shown again. The rows' values are in effect at
## once; whoever shows the page saves them, reverts them, or puts the defaults back (restore_defaults()).
##
## A setting of the declarations has a "title" (a msgid), a "store" ("project": "key" is the full
## name of a project setting; "user": "section" and "key" of UserSettings), a "type" ("bool", "int",
## "float", ...), a "default" for a "user" one (a project setting has the project's own:
## SettingRow.get_default_value()) and, for a number, a "hint" with its "hint_string" as a property
## hint of that kind has it: "range" "min,max,step,suffix:m", "enum" "Name:value,Name:value";
## "cache_size" is the caches' maximum size (SettingCacheSize). "advanced": true puts a setting under
## "Advanced". "excludes" names the keys of the section's settings that cannot be switched on while
## this one is on (TAA or MSAA and FXAA); "depends_on" the key of the one that has to be on for this
## one to be changed; "disabled_by" the key of the one that keeps it from being changed while it is
## on - or, with "disabled_by_values", while it has one of them (TAA while the upscaling is FSR 2.2).
## "restart_required": true marks one that takes effect only after a restart (needs_restart()).
## A setting of no default (SettingRow.get_default_value()) - a "project" one the project has not
## and the declarations give none - gets no row.
##
## The page takes no keys: whoever shows it walks its items (get_items()) and lights the one its
## keyboard is on (set_item_selected()). Its look is the theme's: the rows' (SettingRow), the lists of
## rows (SettingsRows, a VBoxContainer's) and "Advanced" (SettingAdvanced, SettingAdvancedSelected
## while the keyboard is on it, a FoldableContainer's).

## The player set a value of one of its rows, or took it back to the default - in effect, not saved
signal value_set
## "Advanced" was folded - by a click on its title, by the page being hidden; `title` is its item of
## get_items(), where a keyboard on one of its rows goes
signal advanced_folded(title: Control)

const TOGGLE: PackedScene = preload("setting_toggle.tscn")
const SLIDER: PackedScene = preload("setting_slider.tscn")
const OPTION: PackedScene = preload("setting_option.tscn")
const CACHE_SIZE: PackedScene = preload("setting_cache_size.tscn")
const ADVANCED_IDLE: StringName = &"SettingAdvanced"
const ADVANCED_SELECTED: StringName = &"SettingAdvancedSelected"

## The rows of the consumer's own kinds, by a setting's "hint" or, for one of no scene of its hint,
## by its "type" - set before add_settings(); a setting of none of them is the page's own toggle,
## slider, cache size or choice
var row_scenes: Dictionary[String, PackedScene] = {}

var _rows: Array[SettingRow] = []
var _advanced_rows: Array[SettingRow] = []


## A row of each setting of a default, in their order, and the rows linked by the settings'
## "excludes", "depends_on" and "disabled_by" - which name their keys, so the rows are linked once all
## are made
func add_settings(settings: Array) -> void:
    var shown: Array = settings.filter(
        func(setting: Dictionary) -> bool: return not SettingRow.get_default_value(setting) == null
    )
    var rows: Dictionary[String, SettingRow] = {}
    for setting: Dictionary in shown:
        var scene: PackedScene = row_scenes.get(setting.get("hint", ""), row_scenes.get(setting["type"]))
        if not scene:
            scene = (
                TOGGLE if setting["type"] == "bool"
                else SLIDER if setting.get("hint") == "range"
                else CACHE_SIZE if setting.get("hint") == "cache_size"
                else OPTION
            )
        var row: SettingRow = scene.instantiate()
        row.title = setting["title"]
        row.store = SettingRow.STORES[setting["store"]]
        row.section = setting.get("section", "")
        row.key = setting["key"]
        row.default_value = SettingRow.get_default_value(setting)
        row.hint_string = setting.get("hint_string", "")
        row.restart_required = setting.get("restart_required", false)
        if setting.get("advanced", false):
            add_advanced_row(row)
        else:
            add_row(row)
        rows[row.key] = row
    for setting: Dictionary in shown:
        var row: SettingRow = rows[setting["key"]]
        for excluded: String in setting.get("excludes", []):
            rows[excluded].excluding_rows.append(row)
            row.affected_rows.append(rows[excluded])
        if setting.has("depends_on"):
            row.required_rows.append(rows[setting["depends_on"]])
            rows[setting["depends_on"]].affected_rows.append(row)
        if setting.has("disabled_by"):
            row.disabling_rows.append(rows[setting["disabled_by"]])
            rows[setting["disabled_by"]].affected_rows.append(row)
            row.disabling_values = setting.get("disabled_by_values", [])


## A row below the others
func add_row(row: SettingRow) -> void:
    %Rows.add_child(row)
    _rows.append(row)
    row.value_set.connect(value_set.emit)


## A row under "Advanced", which shows from the first one on
func add_advanced_row(row: SettingRow) -> void:
    row.advanced = true
    %AdvancedRows.add_child(row)
    _advanced_rows.append(row)
    row.value_set.connect(value_set.emit)
    %Advanced.visible = true


## A line above the rows that is no setting - a search of them, titles of their columns
func add_header(header: Control) -> void:
    %Content.add_child(header)
    %Content.move_child(header, 0)


## Every row, the advanced ones after the others
func get_rows() -> Array[SettingRow]:
    return _rows + _advanced_rows


## What a keyboard walks, top to bottom: the rows, the advanced title, the advanced rows unfolded -
## those shown (filter_rows())
func get_items() -> Array[Control]:
    var items: Array[Control] = []
    for row: SettingRow in _rows:
        if row.visible:
            items.append(row)
    if %Advanced.visible:
        items.append(%Advanced)
        if not %Advanced.folded:
            for row: SettingRow in _advanced_rows:
                if row.visible:
                    items.append(row)
    return items


## The keyboard's item of get_items() lit, or no more
func set_item_selected(item: Control, p_selected: bool) -> void:
    if item is SettingRow:
        (item as SettingRow).set_selected(p_selected)
    else:
        %Advanced.theme_type_variation = ADVANCED_SELECTED if p_selected else ADVANCED_IDLE


## "Advanced" unfolded when it is folded, folded when it is not
func toggle_advanced() -> void:
    if %Advanced.folded:
        %Advanced.expand()
    else:
        %Advanced.fold()


## Only the rows whose name holds `text` in any language (SettingRow.matches()) are shown, and
## "Advanced" only with one of its own
func filter_rows(text: String) -> void:
    for row: SettingRow in _rows + _advanced_rows:
        row.visible = row.matches(text)
    if _advanced_rows:
        %Advanced.visible = _advanced_rows.any(func(row: SettingRow) -> bool: return row.visible)


func restore_defaults() -> void:
    for row: SettingRow in _rows + _advanced_rows:
        row.restore_default()


func revert() -> void:
    for row: SettingRow in _rows + _advanced_rows:
        row.revert()


## What the settings are opened with, for needs_restart()
func remember_values() -> void:
    for row: SettingRow in _rows + _advanced_rows:
        row.remember_value()


func needs_restart() -> bool:
    return (_rows + _advanced_rows).any(func(row: SettingRow) -> bool: return row.needs_restart())


## "Advanced" opens folded every time the page is shown again
func _notification(what: int) -> void:
    if what == NOTIFICATION_VISIBILITY_CHANGED and not is_visible_in_tree() and _advanced_rows:
        %Advanced.fold()


func _on_advanced_folding_changed(is_folded: bool) -> void:
    if is_folded:
        advanced_folded.emit(%Advanced)
