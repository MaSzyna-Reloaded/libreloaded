extends ReloadedGutTest

## A plugin of the plugin directories is read from its manifest, checked against the components and the
## platform, kept on or off by the player's switch and loaded only when on; the first directory of a
## name is the plugin of that name

const PLUGINS_DIR: String = "user://plugins"
const RES_PLUGINS_DIR: String = "res://plugins"
const PLUGINS_SECTION: String = "plugins"
const GOOD: String = "tests_good"
const NO_MANIFEST: String = "tests_no_manifest"
const BAD_VERSION: String = "tests_bad_version"
const UNMET: String = "tests_unmet"
const OTHER_PLATFORM: String = "tests_other_platform"
const NEEDS_GOOD: String = "tests_needs_good"
const COMPONENT: String = "tests_component"
const ENTRY_SCRIPT: String = "entry.gd"
const ENTRY_SOURCE: String = "extends RuntimePlugin\n"
## A platform no build runs on
const OTHER_PLATFORM_NAME: String = "web.wasm32"
const THIS_PLATFORM: String = "linux.x86_64"

var _dirs: Array[String] = []


func _write_plugin(dir_name: String, manifest: Variant, with_entry: bool = true, root: String = PLUGINS_DIR) -> void:
    var dir: String = root.path_join(dir_name)
    DirAccess.make_dir_recursive_absolute(dir)
    _dirs.append(dir)
    if manifest is Dictionary:
        FileAccess.open(dir.path_join("plugin.json"), FileAccess.WRITE).store_string(JSON.stringify(manifest))
    if with_entry:
        FileAccess.open(dir.path_join(ENTRY_SCRIPT), FileAccess.WRITE).store_string(ENTRY_SOURCE)


func _manifest(name: String, extra: Dictionary = {}) -> Dictionary:
    var manifest: Dictionary = {
        "name": name,
        "version": "1.0.0",
        "entry": ENTRY_SCRIPT,
        "platforms": [THIS_PLATFORM, "windows.x86_64", "macos.arm64", "android.arm64"],
    }
    manifest.merge(extra, true)
    return manifest


func _info(dir_name: String) -> Dictionary:
    for info: Dictionary in RuntimePluginServer.plugin_get_list():
        if info["dir_name"] == dir_name:
            return info
    return {}


func before_each() -> void:
    RuntimePluginServer.component_register(COMPONENT, "1.4.2")


func after_each() -> void:
    for dir: String in _dirs:
        for file: String in DirAccess.get_files_at(dir):
            DirAccess.remove_absolute(dir.path_join(file))
        DirAccess.remove_absolute(dir)
    _dirs.clear()
    DirAccess.remove_absolute(RES_PLUGINS_DIR)
    _dirs.clear()
    RuntimePluginServer.plugins_scan()


func test_component_version() -> void:
    assert_eq(RuntimePluginServer.component_get_version(COMPONENT), "1.4.2")
    assert_true(RuntimePluginServer.component_get_list().has(COMPONENT))
    assert_true(RuntimePluginServer.component_get_list().has("libreloaded"))


func test_valid_plugin_is_listed_and_off() -> void:
    _write_plugin(GOOD, _manifest("Good", {"requires": ["tests_component >= 1.0.0 < 2.0.0"]}))
    RuntimePluginServer.plugins_scan()
    var info: Dictionary = _info(GOOD)
    assert_eq(info["name"], "Good")
    assert_true(info["valid"])
    assert_true(info["can_enable"], str(info["reasons"]))
    assert_false(info["enabled"], "a plugin found for the first time is off")


func test_manifest_failures_are_reported() -> void:
    _write_plugin(NO_MANIFEST, null)
    _write_plugin(BAD_VERSION, _manifest("Bad", {"version": "1.0"}))
    RuntimePluginServer.plugins_scan()
    for dir_name: String in [NO_MANIFEST, BAD_VERSION]:
        var info: Dictionary = _info(dir_name)
        assert_false(info["valid"], dir_name)
        assert_false(info["can_enable"], dir_name)
        assert_false(info["reasons"].is_empty(), dir_name)


func test_unmet_requirement_and_platform_keep_it_off() -> void:
    _write_plugin(UNMET, _manifest("Unmet", {"requires": ["tests_component > 2.0.0", "tests_missing"]}))
    _write_plugin(OTHER_PLATFORM, _manifest("Other", {"platforms": [OTHER_PLATFORM_NAME]}))
    RuntimePluginServer.plugins_scan()
    assert_eq(_info(UNMET)["reasons"].size(), 2)
    assert_false(_info(OTHER_PLATFORM)["can_enable"])
    assert_push_error_count(0)


func test_requirement_of_another_plugin() -> void:
    _write_plugin(GOOD, _manifest("Good"))
    _write_plugin(NEEDS_GOOD, _manifest("Needs", {"requires": ["Good 1.0.0"]}))
    RuntimePluginServer.plugins_scan()
    assert_true(_info(NEEDS_GOOD)["can_enable"], str(_info(NEEDS_GOOD)["reasons"]))


func test_first_directory_of_a_name_is_the_plugin() -> void:
    _write_plugin(GOOD, _manifest("From the user"), true, PLUGINS_DIR)
    _write_plugin(GOOD, _manifest("From the project"), true, RES_PLUGINS_DIR)
    RuntimePluginServer.plugins_scan()
    assert_eq(_info(GOOD)["name"], "From the user")
    assert_eq(_info(GOOD)["dir_path"], PLUGINS_DIR.path_join(GOOD))
    assert_eq(
        _info(GOOD)["dir_paths"],
        PackedStringArray([PLUGINS_DIR.path_join(GOOD), RES_PLUGINS_DIR.path_join(GOOD)]),
        "every directory of the name, in the order they are searched",
    )


func test_plugin_of_the_project_is_found() -> void:
    _write_plugin(GOOD, _manifest("Good"), true, RES_PLUGINS_DIR)
    RuntimePluginServer.plugins_scan()
    assert_eq(_info(GOOD)["dir_path"], RES_PLUGINS_DIR.path_join(GOOD))
    assert_eq(_info(GOOD)["dir_paths"].size(), 1, "a name found once is no duplicate")


func test_no_plugin_is_signed() -> void:
    _write_plugin(GOOD, _manifest("Good"))
    RuntimePluginServer.plugins_scan()
    assert_false(RuntimePluginServer.plugin_is_signed(GOOD))
    assert_false(_info(GOOD)["signed"])


func test_switch_is_kept_and_enabled_plugin_loads() -> void:
    _write_plugin(GOOD, _manifest("Good", {"add_to_scene_tree": true}))
    RuntimePluginServer.plugins_scan()
    RuntimePluginServer.plugin_set_enabled(GOOD, true)
    RuntimePluginServer.plugins_scan()
    assert_true(_info(GOOD)["enabled"])
    var entries: Array = RuntimePluginServer.plugins_load()
    assert_eq(entries.size(), 1)
    assert_true(_info(GOOD)["loaded"])
    for entry: Node in entries:
        entry.free()
    RuntimePluginServer.plugin_set_enabled(GOOD, false)
    RuntimePluginServer.plugins_scan()
    assert_false(_info(GOOD)["enabled"])


func test_plugin_of_code_alone_gets_no_node() -> void:
    _write_plugin(GOOD, _manifest("Good"))
    RuntimePluginServer.plugins_scan()
    assert_false(_info(GOOD)["add_to_scene_tree"], "no node unless the plugin asks for one")
    RuntimePluginServer.plugin_set_enabled(GOOD, true)
    RuntimePluginServer.plugins_scan()
    assert_eq(RuntimePluginServer.plugins_load().size(), 0)
    assert_true(_info(GOOD)["loaded"])
    RuntimePluginServer.plugin_set_enabled(GOOD, false)


func test_scene_tree_of_a_manifest_is_a_boolean() -> void:
    _write_plugin(BAD_VERSION, _manifest("Bad", {"add_to_scene_tree": "yes"}))
    RuntimePluginServer.plugins_scan()
    assert_false(_info(BAD_VERSION)["valid"])
    assert_false(_info(BAD_VERSION)["can_enable"])


func test_plugin_gone_is_dropped_from_the_settings() -> void:
    _write_plugin(GOOD, _manifest("Good"))
    RuntimePluginServer.plugins_scan()
    RuntimePluginServer.plugin_set_enabled(GOOD, true)
    after_each()
    assert_false(UserSettings.section_get_keys(PLUGINS_SECTION).has(GOOD))
    _write_plugin(GOOD, _manifest("Good"))
    RuntimePluginServer.plugins_scan()
    assert_false(_info(GOOD)["enabled"], "a plugin that comes back is off again")


func test_settings_section_holds_the_switches() -> void:
    _write_plugin(GOOD, _manifest("Good"))
    RuntimePluginServer.plugins_scan()
    RuntimePluginServer.plugin_set_enabled(GOOD, true)
    assert_true(UserSettings.get_setting(RuntimePluginServer.plugin_get_settings_section(), GOOD, false))
