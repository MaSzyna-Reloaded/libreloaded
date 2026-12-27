#pragma once
#include "plugins/RuntimePlugin.hpp"
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/hash_set.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/typed_array.hpp>

namespace godot {
    /* The plugins a game takes at run time, from <install directory>/plugins/, user://plugins/ and
     * res://plugins/ - in that order, the first directory of a name being the plugin of that name: each holds a
     * plugin.json (name, description, author, version, entry, platforms, requires), its pack
     * (<directory>.pck), its GDExtension (<directory>.gdextension), or both. The server finds them,
     * validates the manifests, checks what they require against the components registered with it
     * (component_register()) and against each other, keeps which of them the player turned on
     * (UserSettings, section PLUGINS_SECTION) and loads those. It knows no game and no plugin: the
     * names it checks are the ones handed to it. A switch takes effect at the next start - a mounted
     * pack and a loaded extension are never taken out.
     * Not ReloadedPluginServer, which holds the plugins compiled into the library. */
    class RuntimePluginServer : public Object {
            GDCLASS(RuntimePluginServer, Object)

        public:
            /// The directory of the plugins in the directory the game is installed in
            static constexpr const char *INSTALL_PLUGINS_DIR_NAME = "plugins";
            static constexpr const char *USER_PLUGINS_DIR = "user://plugins";
            static constexpr const char *RES_PLUGINS_DIR = "res://plugins";
            static constexpr const char *MANIFEST_FILE = "plugin.json";
            /// UserSettings' section of the plugins turned on: a bool per plugin's directory name
            static constexpr const char *PLUGINS_SECTION = "plugins";
            /// Where a pack puts the files of its plugin, per directory name
            static constexpr const char *PACK_ADDONS_DIR = "res://addons";
            static constexpr const char *PACK_EXTENSION = "pck";
            static constexpr const char *GDEXTENSION_EXTENSION = "gdextension";
            /// The component the core registers itself as
            static constexpr const char *CORE_COMPONENT = "libreloaded";

        private:
            struct Requirement {
                    String name;
                    /// The bounds, each an operator and a version "major.minor.patch"; one "=" for an exact one
                    Vector<String> operators;
                    Vector<String> versions;
            };

            struct Plugin {
                    String dir_name;
                    String dir_path;
                    /// Every directory of the name, in the order the roots are searched: `dir_path` is the first
                    PackedStringArray dir_paths;
                    String name;
                    String description;
                    String author;
                    String version;
                    String entry;
                    PackedStringArray platforms;
                    /// Whether the plugin asked for its entry's node to be added under the scene tree's root
                    bool add_to_scene_tree = false;
                    Vector<Requirement> requirements;
                    /// Why the plugin cannot be turned on: an invalid manifest, a missing platform, engine or
                    /// requirement
                    PackedStringArray reasons;
                    bool manifest_valid = false;
                    bool enabled = false;
                    bool loaded = false;
                    bool has_pack = false;
                    bool has_extension = false;
            };

            static RuntimePluginServer *singleton;

            HashMap<String, String> components;
            Vector<Plugin> plugins;

            static Vector<String> _split_version(const String &p_version);
            /// Negative, zero or positive as `p_a` is below, equal to or above `p_b`; both valid
            static int64_t _compare_versions(const String &p_a, const String &p_b);
            static bool _is_version(const String &p_text);
            /// `p_text` parsed - an empty name when its syntax is wrong
            static Requirement _parse_requirement(const String &p_text);
            static bool _is_platform(const String &p_text);
            static bool _platform_is_current(const String &p_platform);
            /// Whether the component of `p_version` holds every bound of `p_requirement`
            static bool _version_satisfies(const String &p_version, const Requirement &p_requirement);

            /// The directories plugins are searched in, the one a plugin of a name is taken from first
            static PackedStringArray _get_roots();
            Plugin _read_plugin(const String &p_root, const String &p_dir_name) const;
            void _read_manifest(Plugin &p_plugin) const;
            void _check_engine(Plugin &p_plugin) const;
            /// Fills `p_plugin`'s reasons with every requirement `p_available` (name -> version) does not meet
            static void _check_requirements(Plugin &p_plugin, const HashMap<String, String> &p_available);
            /// Where the plugin's entry is read from: its pack's addon directory, or its own directory
            static String _entry_path(const Plugin &p_plugin);
            Dictionary _describe(const Plugin &p_plugin) const;
            /// The extension and pack of `p_plugin` loaded, its entry script loaded and - when the plugin asks for
            /// the scene tree - made; null for none
            RuntimePlugin *_load_plugin(Plugin &p_plugin);

        protected:
            static void _bind_methods();

        public:
            static RuntimePluginServer *get_instance();

            RuntimePluginServer();
            ~RuntimePluginServer() override;

            /// `p_name` and its `p_version` ("major.minor.patch") known to the plugins' requirements; a
            /// second registration of the name replaces the first
            void component_register(const String &p_name, const String &p_version);
            PackedStringArray component_get_list() const;
            String component_get_version(const String &p_name) const;

            /// The plugin directories (_get_roots()) read again: a manifest, its validity, its requirements
            /// and the player's switch. What is loaded stays loaded. A plugin gone from the directory
            /// is dropped from the player's settings, one that came back is off.
            void plugins_scan();
            /// Every plugin found, as {dir_name, dir_path, dir_paths, name, description, author, version, platforms,
            /// add_to_scene_tree, requirements, valid, reasons, can_enable, enabled, loaded, signed}
            TypedArray<Dictionary> plugin_get_list() const;
            /// Whether the plugin in directory `p_dir_name` is signed by an author the game trusts. Nothing is
            /// verified yet: no plugin is signed
            bool plugin_is_signed(const String &p_dir_name) const;
            /// The UserSettings section the player's switches are kept in, a key per plugin's directory
            String plugin_get_settings_section() const;
            /// The player's switch of the plugin in directory `p_dir_name`, kept between starts; a plugin
            /// that cannot be enabled stays off. Takes effect at the next start.
            void plugin_set_enabled(const String &p_dir_name, bool p_enabled);
            /// Scans, then loads every plugin turned on and able to run, in the order their requirements
            /// give. Returns the entry nodes of the plugins that ask for the scene tree (`add_to_scene_tree`), for the
            /// caller to add under the tree's root.
            TypedArray<RuntimePlugin> plugins_load();
            /// The plugins' state a problem report carries
            Dictionary dump_state() const;
    };
} // namespace godot
