#include "plugins/RuntimePluginServer.hpp"
#include "utils/UserSettings.hpp"

#include <godot_cpp/classes/config_file.hpp>
#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/gd_extension_manager.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/script.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/core/memory.hpp>
#include <godot_cpp/templates/hash_set.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace godot {
    namespace {
        /// The operating systems and architectures a manifest's platform names, as Godot's features
        const char *const PLATFORM_SYSTEMS[] = {"linux", "windows", "macos", "android", "ios", "web"};
        const char *const PLATFORM_ARCHITECTURES[] = {"x86_64", "x86_32", "arm64", "arm32",
                                                      "rv64",   "ppc64",  "ppc32", "wasm32"};
        const char *const BOUND_OPERATORS[] = {"<", "<=", ">", ">="};
        constexpr const char *EXACT_OPERATOR = "=";
        constexpr int64_t VERSION_PARTS = 3;
        constexpr int64_t BOUND_TOKENS = 2;
        constexpr int64_t TWO_BOUNDS_TOKENS = 4;
        constexpr const char *LOG_PREFIX = "[RuntimePluginServer] ";
    } // namespace

    template<size_t N>
    static bool contains(const char *const (&p_list)[N], const String &p_text) {
        for (const char *item: p_list) {
            if (p_text == item) {
                return true;
            }
        }
        return false;
    }

    /// "4.7" or "4.7.1" as the engine's major, minor and patch
    static int64_t compare_engine_version(const String &p_wanted) {
        const Dictionary info = Engine::get_singleton()->get_version_info();
        const PackedStringArray parts = p_wanted.split(".");
        const char *const keys[] = {"major", "minor", "patch"};
        for (int64_t index = 0; index < VERSION_PARTS; index++) {
            const int64_t wanted = index < parts.size() ? parts[index].to_int() : 0;
            const int64_t engine = static_cast<int64_t>(info[keys[index]]);
            if (engine != wanted) {
                return engine < wanted ? -1 : 1;
            }
        }
        return 0;
    }

    RuntimePluginServer *RuntimePluginServer::singleton = nullptr;

    void RuntimePluginServer::_bind_methods() {
        ClassDB::bind_method(
                D_METHOD("component_register", "name", "version"), &RuntimePluginServer::component_register);
        ClassDB::bind_method(D_METHOD("component_get_list"), &RuntimePluginServer::component_get_list);
        ClassDB::bind_method(D_METHOD("component_get_version", "name"), &RuntimePluginServer::component_get_version);
        ClassDB::bind_method(D_METHOD("plugins_scan"), &RuntimePluginServer::plugins_scan);
        ClassDB::bind_method(D_METHOD("plugin_get_list"), &RuntimePluginServer::plugin_get_list);
        ClassDB::bind_method(D_METHOD("plugin_is_signed", "dir_name"), &RuntimePluginServer::plugin_is_signed);
        ClassDB::bind_method(
                D_METHOD("plugin_get_settings_section"), &RuntimePluginServer::plugin_get_settings_section);
        ClassDB::bind_method(
                D_METHOD("plugin_set_enabled", "dir_name", "enabled"), &RuntimePluginServer::plugin_set_enabled);
        ClassDB::bind_method(D_METHOD("plugins_load"), &RuntimePluginServer::plugins_load);
        ClassDB::bind_method(D_METHOD("dump_state"), &RuntimePluginServer::dump_state);
    }

    RuntimePluginServer *RuntimePluginServer::get_instance() {
        return singleton;
    }

    RuntimePluginServer::RuntimePluginServer() {
        singleton = this;
    }

    RuntimePluginServer::~RuntimePluginServer() {
        singleton = nullptr;
    }

    Vector<String> RuntimePluginServer::_split_version(const String &p_version) {
        Vector<String> numbers;
        const PackedStringArray parts = p_version.split(".");
        if (parts.size() != VERSION_PARTS) {
            return numbers;
        }
        for (const String &part: parts) {
            if (!part.is_valid_int() || part.begins_with("-") || part.begins_with("+")) {
                return {};
            }
            numbers.push_back(part);
        }
        return numbers;
    }

    bool RuntimePluginServer::_is_version(const String &p_text) {
        return !_split_version(p_text).is_empty();
    }

    int64_t RuntimePluginServer::_compare_versions(const String &p_a, const String &p_b) {
        const Vector<String> a = _split_version(p_a);
        const Vector<String> b = _split_version(p_b);
        for (int64_t index = 0; index < VERSION_PARTS; index++) {
            const int64_t difference = a[index].to_int() - b[index].to_int();
            if (difference != 0) {
                return difference;
            }
        }
        return 0;
    }

    RuntimePluginServer::Requirement RuntimePluginServer::_parse_requirement(const String &p_text) {
        Requirement requirement;
        const PackedStringArray tokens = p_text.strip_edges().split(" ", false);
        if (tokens.is_empty() || _is_version(tokens[0]) || contains(BOUND_OPERATORS, tokens[0])) {
            return requirement;
        }
        const int64_t bounds = tokens.size() - 1;
        if (bounds == 1 && _is_version(tokens[1])) {
            requirement.operators.push_back(EXACT_OPERATOR);
            requirement.versions.push_back(tokens[1]);
        } else if (bounds == BOUND_TOKENS || bounds == TWO_BOUNDS_TOKENS) {
            for (int64_t index = 1; index < tokens.size(); index += BOUND_TOKENS) {
                if (!contains(BOUND_OPERATORS, tokens[index]) || !_is_version(tokens[index + 1])) {
                    return {};
                }
                requirement.operators.push_back(tokens[index]);
                requirement.versions.push_back(tokens[index + 1]);
            }
        } else if (bounds != 0) {
            return requirement;
        }
        requirement.name = tokens[0];
        return requirement;
    }

    bool RuntimePluginServer::_is_platform(const String &p_text) {
        const PackedStringArray parts = p_text.split(".");
        return parts.size() == BOUND_TOKENS && contains(PLATFORM_SYSTEMS, parts[0]) &&
               contains(PLATFORM_ARCHITECTURES, parts[1]);
    }

    bool RuntimePluginServer::_platform_is_current(const String &p_platform) {
        const PackedStringArray parts = p_platform.split(".");
        const OS *os = OS::get_singleton();
        return os->has_feature(parts[0]) && os->has_feature(parts[1]);
    }

    bool RuntimePluginServer::_version_satisfies(const String &p_version, const Requirement &p_requirement) {
        for (int64_t index = 0; index < p_requirement.operators.size(); index++) {
            const String &op = p_requirement.operators[index];
            const int64_t order = _compare_versions(p_version, p_requirement.versions[index]);
            bool holds = order >= 0;
            if (op == EXACT_OPERATOR) {
                holds = order == 0;
            } else if (op == "<") {
                holds = order < 0;
            } else if (op == "<=") {
                holds = order <= 0;
            } else if (op == ">") {
                holds = order > 0;
            }
            if (!holds) {
                return false;
            }
        }
        return true;
    }

    void RuntimePluginServer::_read_manifest(Plugin &p_plugin) const {
        const String path = p_plugin.dir_path.path_join(MANIFEST_FILE);
        if (!FileAccess::file_exists(path)) {
            p_plugin.reasons.push_back(String("No ") + MANIFEST_FILE + " in the plugin's directory.");
            return;
        }
        Ref<JSON> json;
        json.instantiate();
        if (json->parse(FileAccess::get_file_as_string(path)) != OK) {
            p_plugin.reasons.push_back(
                    "The manifest is not valid JSON: " + json->get_error_message() + " (line " +
                    String::num_int64(json->get_error_line()) + ").");
            return;
        }
        const Variant data = json->get_data();
        if (data.get_type() != Variant::DICTIONARY) {
            p_plugin.reasons.push_back("The manifest is not a JSON object.");
            return;
        }
        const Dictionary manifest = data;
        PackedStringArray problems;

        const char *const required_strings[] = {"name", "version", "entry"};
        for (const char *key: required_strings) {
            if (manifest.get(key, Variant()).get_type() != Variant::STRING || String(manifest[key]).is_empty()) {
                problems.push_back(String("\"") + key + "\" is missing or is not a text.");
            }
        }
        const char *const optional_strings[] = {"description", "author"};
        for (const char *key: optional_strings) {
            if (manifest.has(key) && manifest[key].get_type() != Variant::STRING) {
                problems.push_back(String("\"") + key + "\" is not a text.");
            }
        }
        const Variant add_to_scene_tree = manifest.get("add_to_scene_tree", false);
        if (add_to_scene_tree.get_type() != Variant::BOOL) {
            problems.push_back("\"add_to_scene_tree\" is not true or false.");
        } else {
            p_plugin.add_to_scene_tree = add_to_scene_tree;
        }
        p_plugin.name = manifest.get("name", "");
        p_plugin.description = manifest.get("description", "");
        p_plugin.author = manifest.get("author", "");
        p_plugin.version = manifest.get("version", "");
        p_plugin.entry = manifest.get("entry", "");
        if (p_plugin.name.is_empty() || manifest.get("name", Variant()).get_type() != Variant::STRING) {
            p_plugin.name = p_plugin.dir_name;
        }
        if (!p_plugin.version.is_empty() && !_is_version(p_plugin.version)) {
            problems.push_back("\"version\" is not major.minor.patch.");
        }

        if (!p_plugin.entry.is_empty()) {
            if (p_plugin.entry.is_absolute_path() || p_plugin.entry.begins_with("/") || p_plugin.entry.contains("..") ||
                p_plugin.entry.contains(":")) {
                problems.push_back("\"entry\" is not a path inside the plugin's directory.");
            } else if (!p_plugin.has_pack && !FileAccess::file_exists(p_plugin.dir_path.path_join(p_plugin.entry))) {
                problems.push_back("\"entry\" names no file of the plugin's directory.");
            }
        }

        const Variant platforms = manifest.get("platforms", Variant());
        bool platform_here = false;
        if (platforms.get_type() != Variant::ARRAY || Array(platforms).is_empty()) {
            problems.push_back("\"platforms\" is missing or is not a list.");
        } else {
            for (const Variant &item: Array(platforms)) {
                if (item.get_type() != Variant::STRING || !_is_platform(item)) {
                    problems.push_back("\"platforms\" names a platform that is not <system>.<architecture>.");
                    continue;
                }
                p_plugin.platforms.push_back(item);
                platform_here = platform_here || _platform_is_current(item);
            }
        }

        const Variant requirements = manifest.get("requires", Array());
        if (requirements.get_type() != Variant::ARRAY) {
            problems.push_back("\"requires\" is not a list.");
        } else {
            for (const Variant &item: Array(requirements)) {
                const Requirement requirement =
                        item.get_type() == Variant::STRING ? _parse_requirement(item) : Requirement();
                if (requirement.name.is_empty()) {
                    problems.push_back(
                            "\"requires\" holds a requirement that is not <name> [<operator> <version>]: " +
                            String(item));
                    continue;
                }
                p_plugin.requirements.push_back(requirement);
            }
        }

        if (!problems.is_empty()) {
            p_plugin.reasons.append_array(problems);
            return;
        }
        p_plugin.manifest_valid = true;
        if (!platform_here) {
            p_plugin.reasons.push_back("Made for " + String(", ").join(p_plugin.platforms) + " only.");
        }
    }

    void RuntimePluginServer::_check_engine(Plugin &p_plugin) const {
        if (!p_plugin.has_extension) {
            return;
        }
        Ref<ConfigFile> extension;
        extension.instantiate();
        const String path = p_plugin.dir_path.path_join(p_plugin.dir_name + String(".") + GDEXTENSION_EXTENSION);
        if (extension->load(path) != OK) {
            p_plugin.reasons.push_back("The extension's file cannot be read.");
            return;
        }
        const String minimum = extension->get_value("configuration", "compatibility_minimum", "");
        const String maximum = extension->get_value("configuration", "compatibility_maximum", "");
        if (!minimum.is_empty() && compare_engine_version(minimum) < 0) {
            p_plugin.reasons.push_back("The extension is made for the engine " + minimum + " and newer.");
        }
        if (!maximum.is_empty() && compare_engine_version(maximum) > 0) {
            p_plugin.reasons.push_back("The extension is made for the engine " + maximum + " and older.");
        }
    }

    void RuntimePluginServer::_check_requirements(Plugin &p_plugin, const HashMap<String, String> &p_available) {
        for (const Requirement &requirement: p_plugin.requirements) {
            const auto found = p_available.find(requirement.name);
            if (!found) {
                p_plugin.reasons.push_back("Requires " + requirement.name + ", which is not there.");
            } else if (!_version_satisfies(found->value, requirement)) {
                String bounds;
                for (int64_t index = 0; index < requirement.operators.size(); index++) {
                    bounds += " " + requirement.operators[index] + " " + requirement.versions[index];
                }
                p_plugin.reasons.push_back("Requires " + requirement.name + bounds + ", found " + found->value + ".");
            }
        }
    }

    PackedStringArray RuntimePluginServer::_get_roots() {
        PackedStringArray roots;
        roots.push_back(OS::get_singleton()->get_executable_path().get_base_dir().path_join(INSTALL_PLUGINS_DIR_NAME));
        roots.push_back(USER_PLUGINS_DIR);
        roots.push_back(RES_PLUGINS_DIR);
        return roots;
    }

    RuntimePluginServer::Plugin
    RuntimePluginServer::_read_plugin(const String &p_root, const String &p_dir_name) const {
        Plugin plugin;
        plugin.dir_name = p_dir_name;
        plugin.dir_path = p_root.path_join(p_dir_name);
        plugin.dir_paths.push_back(plugin.dir_path);
        plugin.name = p_dir_name;
        plugin.has_pack = FileAccess::file_exists(plugin.dir_path.path_join(p_dir_name + String(".") + PACK_EXTENSION));
        plugin.has_extension =
                FileAccess::file_exists(plugin.dir_path.path_join(p_dir_name + String(".") + GDEXTENSION_EXTENSION));
        _read_manifest(plugin);
        if (plugin.manifest_valid) {
            _check_engine(plugin);
        }
        return plugin;
    }

    String RuntimePluginServer::_entry_path(const Plugin &p_plugin) {
        if (p_plugin.has_pack) {
            return String(PACK_ADDONS_DIR).path_join(p_plugin.dir_name).path_join(p_plugin.entry);
        }
        return p_plugin.dir_path.path_join(p_plugin.entry);
    }

    void RuntimePluginServer::component_register(const String &p_name, const String &p_version) {
        ERR_FAIL_COND_MSG(p_name.is_empty(), "A component has a name.");
        ERR_FAIL_COND_MSG(!_is_version(p_version), "A component's version is major.minor.patch: " + p_version);
        components[p_name] = p_version;
    }

    PackedStringArray RuntimePluginServer::component_get_list() const {
        PackedStringArray names;
        for (const KeyValue<String, String> &item: components) {
            names.push_back(item.key);
        }
        names.sort();
        return names;
    }

    String RuntimePluginServer::component_get_version(const String &p_name) const {
        const auto found = components.find(p_name);
        return found ? found->value : String();
    }

    void RuntimePluginServer::plugins_scan() {
        UserSettings *settings = UserSettings::get_instance();
        ERR_FAIL_NULL_MSG(settings, "UserSettings is needed to know which plugins are on.");

        HashMap<String, bool> was_loaded;
        for (const Plugin &plugin: plugins) {
            was_loaded[plugin.dir_name] = plugin.loaded;
        }
        plugins.clear();
        // a directory name found in an earlier root is that plugin: the same name in a later one is not read,
        // only its path is kept
        HashMap<String, int64_t> index_of;
        for (const String &root: _get_roots()) {
            if (!DirAccess::dir_exists_absolute(root)) {
                continue;
            }
            PackedStringArray found = DirAccess::get_directories_at(root);
            found.sort();
            for (const String &dir_name: found) {
                const auto known = index_of.find(dir_name);
                if (known) {
                    plugins.write[known->value].dir_paths.push_back(root.path_join(dir_name));
                    continue;
                }
                index_of[dir_name] = plugins.size();
                Plugin plugin = _read_plugin(root, dir_name);
                plugin.loaded = was_loaded.has(dir_name) && was_loaded[dir_name];
                plugins.push_back(plugin);
            }
        }

        // what a requirement can name: the components and every plugin whose manifest is valid
        HashMap<String, String> available;
        for (const KeyValue<String, String> &item: components) {
            available[item.key] = item.value;
        }
        for (const Plugin &plugin: plugins) {
            if (plugin.manifest_valid && !available.has(plugin.name)) {
                available[plugin.name] = plugin.version;
            }
        }
        for (Plugin &plugin: plugins) {
            if (plugin.manifest_valid) {
                _check_requirements(plugin, available);
            }
            plugin.enabled =
                    plugin.reasons.is_empty() && bool(settings->get_setting(PLUGINS_SECTION, plugin.dir_name, false));
        }

        // a plugin gone from the directory is dropped from the player's settings
        bool dropped = false;
        for (const String &key: settings->section_get_keys(PLUGINS_SECTION)) {
            if (!index_of.has(key)) {
                settings->erase_setting(PLUGINS_SECTION, key);
                dropped = true;
            }
        }
        if (dropped) {
            settings->save_config();
        }
    }

    Dictionary RuntimePluginServer::_describe(const Plugin &p_plugin) const {
        Dictionary info;
        info["dir_name"] = p_plugin.dir_name;
        info["dir_path"] = p_plugin.dir_path;
        info["dir_paths"] = p_plugin.dir_paths;
        info["name"] = p_plugin.name;
        info["description"] = p_plugin.description;
        info["author"] = p_plugin.author;
        info["version"] = p_plugin.version;
        info["platforms"] = p_plugin.platforms;
        info["add_to_scene_tree"] = p_plugin.add_to_scene_tree;
        PackedStringArray requirements;
        for (const Requirement &requirement: p_plugin.requirements) {
            String text = requirement.name;
            for (int64_t index = 0; index < requirement.operators.size(); index++) {
                text += String(" ") +
                        (requirement.operators[index] == EXACT_OPERATOR ? ""
                                                                        : requirement.operators[index] + String(" ")) +
                        requirement.versions[index];
            }
            requirements.push_back(text);
        }
        info["requirements"] = requirements;
        info["valid"] = p_plugin.manifest_valid;
        info["reasons"] = p_plugin.reasons;
        info["can_enable"] = p_plugin.reasons.is_empty();
        info["enabled"] = p_plugin.enabled;
        info["loaded"] = p_plugin.loaded;
        info["signed"] = plugin_is_signed(p_plugin.dir_name);
        return info;
    }

    TypedArray<Dictionary> RuntimePluginServer::plugin_get_list() const {
        TypedArray<Dictionary> list;
        for (const Plugin &plugin: plugins) {
            list.push_back(_describe(plugin));
        }
        return list;
    }

    bool RuntimePluginServer::plugin_is_signed(const String &p_dir_name) const {
        return false;
    }

    String RuntimePluginServer::plugin_get_settings_section() const {
        return PLUGINS_SECTION;
    }

    void RuntimePluginServer::plugin_set_enabled(const String &p_dir_name, const bool p_enabled) {
        UserSettings *settings = UserSettings::get_instance();
        ERR_FAIL_NULL_MSG(settings, "UserSettings is needed to keep which plugins are on.");
        for (Plugin &plugin: plugins) {
            if (plugin.dir_name != p_dir_name) {
                continue;
            }
            ERR_FAIL_COND_MSG(
                    p_enabled && !plugin.reasons.is_empty(), "The plugin " + p_dir_name + " cannot be turned on.");
            plugin.enabled = p_enabled;
            settings->persist_setting(PLUGINS_SECTION, p_dir_name, p_enabled);
            return;
        }
        ERR_FAIL_MSG("No plugin in the directory " + p_dir_name + ".");
    }

    RuntimePlugin *RuntimePluginServer::_load_plugin(Plugin &p_plugin) {
        const String extension_file = p_plugin.dir_name + String(".") + GDEXTENSION_EXTENSION;
        if (p_plugin.has_pack) {
            const String pack = ProjectSettings::get_singleton()->globalize_path(
                    p_plugin.dir_path.path_join(p_plugin.dir_name + String(".") + PACK_EXTENSION));
            if (!ProjectSettings::get_singleton()->load_resource_pack(pack, false)) {
                p_plugin.reasons.push_back("The pack cannot be mounted.");
                return nullptr;
            }
        }
        PackedStringArray extensions;
        if (p_plugin.has_extension) {
            extensions.push_back(extension_file);
        }
        if (p_plugin.entry.ends_with(String(".") + GDEXTENSION_EXTENSION) && p_plugin.entry != extension_file) {
            extensions.push_back(p_plugin.entry);
        }
        for (const String &file: extensions) {
            const String path = ProjectSettings::get_singleton()->globalize_path(p_plugin.dir_path.path_join(file));
            const GDExtensionManager::LoadStatus status = GDExtensionManager::get_singleton()->load_extension(path);
            if (status != GDExtensionManager::LOAD_STATUS_OK &&
                status != GDExtensionManager::LOAD_STATUS_ALREADY_LOADED) {
                p_plugin.reasons.push_back(
                        "The extension " + file + " cannot be loaded (status " + String::num_int64(status) + ").");
                return nullptr;
            }
        }
        if (!p_plugin.entry.ends_with(".gd")) {
            p_plugin.loaded = true;
            return nullptr;
        }
        const String entry = _entry_path(p_plugin);
        const Ref<Script> script = ResourceLoader::get_singleton()->load(entry);
        if (script.is_null()) {
            p_plugin.reasons.push_back("The entry " + entry + " cannot be loaded.");
            return nullptr;
        }
        if (!p_plugin.add_to_scene_tree) {
            p_plugin.loaded = true;
            return nullptr;
        }
        // a script's class is not known at build time: it is made by the script itself
        const Variant made = script->call("new");
        Object *object = made.get_type() == Variant::OBJECT ? static_cast<Object *>(made) : nullptr;
        RuntimePlugin *plugin = Object::cast_to<RuntimePlugin>(object);
        if (plugin == nullptr) {
            if (object != nullptr && !object->is_class("RefCounted")) {
                memdelete(object);
            }
            p_plugin.reasons.push_back("The entry " + entry + " is not a RuntimePlugin.");
            return nullptr;
        }
        plugin->set_name(p_plugin.dir_name);
        p_plugin.loaded = true;
        return plugin;
    }

    TypedArray<RuntimePlugin> RuntimePluginServer::plugins_load() {
        plugins_scan();
        int64_t wanted = 0;
        for (const Plugin &plugin: plugins) {
            wanted += plugin.enabled && !plugin.loaded && plugin.reasons.is_empty() ? 1 : 0;
        }
        UtilityFunctions::print(LOG_PREFIX, "Loading ", wanted, " plugin(s) out of ", plugins.size(), " found...");
        TypedArray<RuntimePlugin> entries;
        // the plugins in the order their requirements give: one is loaded once every plugin it names is
        HashSet<String> loaded_names;
        int64_t loaded_count = 0;
        bool progress = true;
        while (progress) {
            progress = false;
            for (Plugin &plugin: plugins) {
                if (plugin.loaded || !plugin.enabled || !plugin.reasons.is_empty()) {
                    continue;
                }
                bool ready = true;
                for (const Requirement &requirement: plugin.requirements) {
                    ready = ready && (components.has(requirement.name) || loaded_names.has(requirement.name));
                }
                if (!ready) {
                    continue;
                }
                progress = true;
                UtilityFunctions::print(
                        LOG_PREFIX, "Loading ", plugin.name, " ", plugin.version, " from ", plugin.dir_path);
                RuntimePlugin *entry = _load_plugin(plugin);
                if (!plugin.loaded) {
                    UtilityFunctions::push_warning(
                            LOG_PREFIX, "Failed to load ", plugin.name, ": ", String(" ").join(plugin.reasons));
                    continue;
                }
                loaded_names.insert(plugin.name);
                loaded_count++;
                UtilityFunctions::print(LOG_PREFIX, "Loaded ", plugin.name);
                if (entry != nullptr) {
                    entries.push_back(entry);
                }
            }
        }
        for (Plugin &plugin: plugins) {
            if (plugin.enabled && !plugin.loaded && plugin.reasons.is_empty()) {
                plugin.reasons.push_back("Requires a plugin that is off or that could not be loaded.");
                UtilityFunctions::push_warning(LOG_PREFIX, "Failed to load ", plugin.name, ": ", plugin.reasons[0]);
            }
        }
        UtilityFunctions::print(LOG_PREFIX, "Loaded ", loaded_count, " of ", wanted, " plugin(s).");
        return entries;
    }

    Dictionary RuntimePluginServer::dump_state() const {
        Dictionary state;
        Dictionary component_versions;
        for (const KeyValue<String, String> &item: components) {
            component_versions[item.key] = item.value;
        }
        state["components"] = component_versions;
        state["plugins"] = plugin_get_list();
        return state;
    }
} // namespace godot
