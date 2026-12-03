#include "rendering/DynamicTextureServer.hpp"

#include "rendering/DrawingServer.hpp"
#include "rendering/ModelRenderingBackend.hpp"
#include "rendering/ModelRenderingServer.hpp"
#include "scripting/LuaTextureNode.hpp"
#include <godot_cpp/classes/base_material3d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/window.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <utility>

namespace godot {
    namespace {
        /* The display shader's uniforms: the drawing, the model material's look, whether it glows, and
         * the count of copies the drawing spans with the way they go in the mesh's frame */
        const char *const DRAWING_UNIFORM = "drawing";
        const char *const ALBEDO_UNIFORM = "albedo_color";
        const char *const ROUGHNESS_UNIFORM = "roughness";
        const char *const METALLIC_UNIFORM = "metallic";
        const char *const GLOWING_UNIFORM = "glowing";
        const char *const EMISSION_UNIFORM = "emission_color";
        const char *const EMISSION_ENERGY_UNIFORM = "emission_energy";
        const char *const COPY_COUNT_UNIFORM = "copy_count";
        const char *const STEP_UNIFORM = "step_direction";
        /// A model material's display (the model format's 4.17) in its extras, and its keys
        const char *const EXTRAS_META = "extras";
        const char *const DISPLAY_KEY = "display";
        const char *const TYPE_KEY = "type";
        const char *const STYLE_KEY = "style";
        const char *const SIZE_KEY = "size";
        /// A display's input set by an instance's channel, of its name after it
        const char *const CHANNEL_PREFIX = "display.";
        /// The most times the copies are counted anew of the text they show, its width settling
        constexpr int COUNT_PASSES = 2;
    } // namespace

    DynamicTextureServer *DynamicTextureServer::singleton = nullptr;
    const char *DynamicTextureServer::type_changed_signal = "type_changed";

    void DynamicTextureServer::_bind_methods() {
        ClassDB::bind_method(
                D_METHOD("type_register", "type", "inputs", "resolver"), &DynamicTextureServer::type_register);
        ClassDB::bind_method(D_METHOD("type_unregister", "type"), &DynamicTextureServer::type_unregister);
        ClassDB::bind_method(D_METHOD("type_get_list"), &DynamicTextureServer::type_get_list);
        ClassDB::bind_method(D_METHOD("type_find", "names"), &DynamicTextureServer::type_find);
        ClassDB::bind_method(D_METHOD("type_get_inputs", "type"), &DynamicTextureServer::type_get_inputs);
        ClassDB::bind_method(
                D_METHOD("type_resolve", "type", "context", "overrides"), &DynamicTextureServer::type_resolve);
        ClassDB::bind_method(D_METHOD("type_refresh", "type"), &DynamicTextureServer::type_refresh);
        ClassDB::bind_method(
                D_METHOD("style_register", "style", "script_path", "types"), &DynamicTextureServer::style_register);
        ClassDB::bind_method(D_METHOD("style_get_types", "style"), &DynamicTextureServer::style_get_types);
        ClassDB::bind_method(D_METHOD("style_unregister", "style"), &DynamicTextureServer::style_unregister);
        ClassDB::bind_method(D_METHOD("style_get_list"), &DynamicTextureServer::style_get_list);
        ClassDB::bind_method(D_METHOD("style_find", "names", "type"), &DynamicTextureServer::style_find);
        ClassDB::bind_method(
                D_METHOD("texture_acquire", "type", "style", "inputs", "size"), &DynamicTextureServer::texture_acquire);
        ClassDB::bind_method(
                D_METHOD("texture_get_needed_width", "texture"), &DynamicTextureServer::texture_get_needed_width);
        ClassDB::bind_method(D_METHOD("display_set_shader", "shader"), &DynamicTextureServer::display_set_shader);
        ClassDB::bind_method(
                D_METHOD("instance_set_context", "instance", "context"), &DynamicTextureServer::instance_set_context);
        ClassDB::bind_method(D_METHOD("texture_release", "texture"), &DynamicTextureServer::texture_release);
        ADD_SIGNAL(MethodInfo(type_changed_signal, PropertyInfo(Variant::STRING_NAME, "type")));
    }

    DynamicTextureServer *DynamicTextureServer::get_instance() {
        return singleton;
    }

    DynamicTextureServer::DynamicTextureServer() {
        singleton = this;
    }

    DynamicTextureServer::~DynamicTextureServer() {
        Node *holder_node = Object::cast_to<Node>(ObjectDB::get_instance(holder));
        if (holder_node != nullptr) {
            holder_node->queue_free();
        }
        singleton = nullptr;
    }

    void DynamicTextureServer::type_register(
            const StringName &p_type, const PackedStringArray &p_inputs, const Callable &p_resolver) {
        types[p_type] = Type{p_inputs, p_resolver};
    }

    void DynamicTextureServer::type_unregister(const StringName &p_type) {
        types.erase(p_type);
    }

    PackedStringArray DynamicTextureServer::type_get_list() const {
        PackedStringArray list;
        for (const KeyValue<StringName, Type> &type: types) {
            list.push_back(type.key);
        }
        list.sort();
        return list;
    }

    PackedStringArray DynamicTextureServer::type_get_inputs(const StringName &p_type) const {
        const Type *type = types.getptr(p_type);
        return type != nullptr ? type->inputs : PackedStringArray();
    }

    Dictionary DynamicTextureServer::type_resolve(
            const StringName &p_type, const Variant &p_context, const Dictionary &p_overrides) const {
        const Type *type = types.getptr(p_type);
        Dictionary inputs;
        if (type == nullptr) {
            return inputs;
        }
        const Variant resolved = type->resolver.is_valid() ? type->resolver.call(p_context) : Variant();
        const Dictionary given = resolved.get_type() == Variant::DICTIONARY ? Dictionary(resolved) : Dictionary();
        for (const String &input: type->inputs) {
            inputs[input] = String(p_overrides.get(input, given.get(input, String())));
        }
        return inputs;
    }

    void DynamicTextureServer::type_refresh(const StringName &p_type) {
        Vector<RID> showing;
        for (const KeyValue<RID, Shown> &entry: shown) {
            for (const Display &display: entry.value.displays) {
                if (display.types.has(p_type)) {
                    showing.push_back(entry.key);
                    break;
                }
            }
        }
        for (const RID &instance: showing) {
            _instance_refresh(instance);
        }
        emit_signal(type_changed_signal, p_type);
    }

    void DynamicTextureServer::style_register(
            const StringName &p_style, const String &p_script_path, const PackedStringArray &p_types) {
        styles[p_style] = Style{p_script_path, p_types};
    }

    PackedStringArray DynamicTextureServer::style_get_types(const StringName &p_style) const {
        const Style *style = styles.getptr(p_style);
        return style != nullptr ? style->types : PackedStringArray();
    }

    void DynamicTextureServer::style_unregister(const StringName &p_style) {
        styles.erase(p_style);
    }

    PackedStringArray DynamicTextureServer::style_get_list() const {
        PackedStringArray list;
        for (const KeyValue<StringName, Style> &style: styles) {
            list.push_back(style.key);
        }
        list.sort();
        return list;
    }

    StringName DynamicTextureServer::type_find(const PackedStringArray &p_names) const {
        for (const String &name: p_names) {
            if (types.has(name)) {
                return name;
            }
        }
        return {};
    }

    StringName DynamicTextureServer::style_find(const PackedStringArray &p_names, const StringName &p_type) const {
        for (const String &name: p_names) {
            const Style *style = styles.getptr(name);
            if (style != nullptr && style->types.has(p_type)) {
                return name;
            }
        }
        return {};
    }

    String DynamicTextureServer::_key(
            const StringName &p_type, const StringName &p_style, const Dictionary &p_inputs, const Vector2i &p_size) {
        PackedStringArray names;
        for (const Variant &name: p_inputs.keys()) {
            names.push_back(name);
        }
        names.sort();
        Array values;
        for (const String &name: names) {
            values.push_back(name);
            values.push_back(p_inputs[name]);
        }
        return vformat("%s|%s|%dx%d|%s", p_type, p_style, p_size.x, p_size.y, JSON::stringify(values));
    }

    Node *DynamicTextureServer::_holder() {
        Node *holder_node = Object::cast_to<Node>(ObjectDB::get_instance(holder));
        if (holder_node != nullptr) {
            return holder_node;
        }
        SceneTree *tree = Object::cast_to<SceneTree>(Engine::get_singleton()->get_main_loop());
        if (tree == nullptr || tree->get_root() == nullptr) {
            return nullptr;
        }
        holder_node = memnew(Node);
        holder_node->set_name("DynamicTextures");
        tree->get_root()->add_child(holder_node);
        holder = ObjectID(holder_node->get_instance_id());
        return holder_node;
    }

    Ref<Texture2D> DynamicTextureServer::texture_acquire(
            const StringName &p_type, const StringName &p_style, const Dictionary &p_inputs, const Vector2i &p_size) {
        const Style *style = styles.getptr(p_style);
        if (style == nullptr) {
            return {};
        }
        const Vector2i size = p_size.x > 0 && p_size.y > 0 ? p_size : Vector2i(DEFAULT_WIDTH, DEFAULT_HEIGHT);
        const String key = _key(p_type, p_style, p_inputs, size);
        Drawn *found = drawn.getptr(key);
        if (found != nullptr) {
            found->uses += 1;
            return found->texture;
        }
        Drawn made;
        made.texture.instantiate();
        made.texture->set_texture_size(size);
        made.uses = 1;
        // the style's script draws the inputs - its variables - while its node is in the tree
        Node *holder_node = _holder();
        if (holder_node != nullptr) {
            LuaTextureNode *node = memnew(LuaTextureNode);
            node->set_texture(made.texture);
            node->set_script_variables(p_inputs);
            node->set_script_path(style->script_path);
            // its script draws as it enters the tree, telling the width it needs
            holder_node->add_child(node);
            made.node = ObjectID(node->get_instance_id());
            const DrawingServer *drawings = DrawingServer::get_instance();
            made.needed_width = drawings != nullptr ? drawings->drawing_get_needed_width(node->get_drawing()) : 0;
        }
        drawn[key] = made;
        return made.texture;
    }

    int32_t DynamicTextureServer::texture_get_needed_width(const Ref<Texture2D> &p_texture) const {
        for (const KeyValue<String, Drawn> &entry: drawn) {
            if (entry.value.texture == p_texture) {
                return entry.value.needed_width;
            }
        }
        return 0;
    }

    void DynamicTextureServer::texture_release(const Ref<Texture2D> &p_texture) {
        for (KeyValue<String, Drawn> &entry: drawn) {
            if (entry.value.texture != p_texture) {
                continue;
            }
            entry.value.uses -= 1;
            if (entry.value.uses > 0) {
                return;
            }
            Node *node = Object::cast_to<Node>(ObjectDB::get_instance(entry.value.node));
            if (node != nullptr) {
                node->queue_free();
            }
            drawn.erase(entry.key);
            return;
        }
    }

    PackedStringArray DynamicTextureServer::_names(const Variant &p_names) {
        PackedStringArray names;
        if (p_names.get_type() == Variant::ARRAY) {
            for (const Variant &name: Array(p_names)) {
                names.push_back(String(name));
            }
        } else if (!String(p_names).is_empty()) {
            names.push_back(String(p_names));
        }
        return names;
    }

    void DynamicTextureServer::display_set_shader(const Ref<Shader> &p_shader) {
        display_shader = p_shader;
        ModelRenderingServer *models = ModelRenderingServer::get_instance();
        ERR_FAIL_NULL(models);
        // the model instances followed: built, cleared, freed, their channels set
        if (!instances_followed) {
            models->connect(
                    ModelRenderingServer::instance_built_signal,
                    callable_mp(this, &DynamicTextureServer::_on_instance_built));
            models->connect(
                    ModelRenderingServer::instance_cleared_signal,
                    callable_mp(this, &DynamicTextureServer::_on_instance_cleared));
            models->connect(
                    ModelRenderingServer::instance_freed_signal,
                    callable_mp(this, &DynamicTextureServer::_on_instance_freed));
            models->connect(
                    ModelRenderingServer::instance_channels_changed_signal,
                    callable_mp(this, &DynamicTextureServer::_on_instance_channels_changed));
            instances_followed = true;
        }
        Vector<RID> instances;
        for (const KeyValue<RID, Shown> &entry: shown) {
            instances.push_back(entry.key);
        }
        for (const RID &instance: instances) {
            _instance_refresh(instance);
        }
    }

    void DynamicTextureServer::instance_set_context(const RID &p_instance, const Variant &p_context) {
        shown[p_instance].context = p_context;
        _instance_refresh(p_instance);
    }

    void DynamicTextureServer::_on_instance_built(const RID &p_instance) {
        shown[p_instance].built = true;
        _instance_refresh(p_instance);
    }

    void DynamicTextureServer::_on_instance_cleared(const RID &p_instance) {
        Shown *instance = shown.getptr(p_instance);
        if (instance != nullptr) {
            instance->built = false;
        }
    }

    void DynamicTextureServer::_on_instance_freed(const RID &p_instance) {
        Shown *instance = shown.getptr(p_instance);
        if (instance != nullptr) {
            _instance_release(*instance);
            shown.erase(p_instance);
        }
    }

    void DynamicTextureServer::_on_instance_channels_changed(const RID &p_instance, const Dictionary &p_channels) {
        // an instance of no displays left alone; one not built yet keeps them for when it is
        Shown *instance = shown.getptr(p_instance);
        if (instance != nullptr && instance->read && instance->displays.is_empty()) {
            return;
        }
        Dictionary channels;
        for (const Variant &key: p_channels.keys()) {
            if (String(key).begins_with(CHANNEL_PREFIX)) {
                channels[key] = p_channels[key];
            }
        }
        if (instance == nullptr && channels.is_empty()) {
            return;
        }
        Shown &kept = shown[p_instance];
        if (!(kept.channels == channels)) {
            kept.channels = std::move(channels);
            _instance_refresh(p_instance);
        }
    }

    void DynamicTextureServer::_instance_release(Shown &p_shown) {
        for (const Ref<Texture2D> &texture: p_shown.textures) {
            texture_release(texture);
        }
        p_shown.textures.clear();
        for (const String &key: p_shown.keys) {
            DrawnMaterial *shared = drawn_materials.getptr(key);
            if (shared != nullptr && --shared->uses <= 0) {
                drawn_materials.erase(key);
            }
        }
        p_shown.keys.clear();
    }

    void DynamicTextureServer::_instance_refresh(const RID &p_instance) {
        ModelRenderingServer *models = ModelRenderingServer::get_instance();
        Shown *found = shown.getptr(p_instance);
        if (models == nullptr || found == nullptr || !found->built || display_shader.is_null()) {
            return;
        }
        Shown &instance = *found;
        // its model's display materials, read once
        if (!instance.read) {
            for (const Variant &item: models->instance_get_materials(p_instance)) {
                const Ref<Material> material = item;
                const Variant display =
                        material.is_valid() && material->has_meta(EXTRAS_META)
                                ? Dictionary(material->get_meta(EXTRAS_META)).get(DISPLAY_KEY, Variant())
                                : Variant();
                if (display.get_type() != Variant::DICTIONARY) {
                    continue;
                }
                const Dictionary data = display;
                const Array size = data.get(SIZE_KEY, Array());
                instance.displays.push_back(
                        Display{
                                material,
                                _names(data.get(TYPE_KEY, Variant())),
                                _names(data.get(STYLE_KEY, Variant())),
                                size.size() == 2 ? Vector2i(int(size[0]), int(size[1]))
                                                 : Vector2i(DEFAULT_WIDTH, DEFAULT_HEIGHT),
                        });
            }
            instance.read = true;
        }
        if (instance.displays.is_empty()) {
            return;
        }
        const Dictionary repeat = models->instance_get_repeat(p_instance);
        const Dictionary spanning = repeat.get(ModelRenderingBackend::REPEAT_MATERIALS, Dictionary());
        // as many copies as the text needs of a part whose count follows its text; else as many as
        // it draws, the text within them
        const bool fit = repeat.get(ModelRenderingBackend::REPEAT_FIT, false);
        const int64_t fixed = fit ? 0 : int64_t(repeat.get(ModelRenderingBackend::REPEAT_COUNT, 1));
        int64_t count = fixed > 0 ? fixed : MAX(instance.needed_count, int64_t(1));
        Dictionary overrides;
        for (int pass = 0; pass < COUNT_PASSES; ++pass) {
            // the textures and materials shown before let go only once the new ones are taken: the
            // same text drawn again is the same texture, never drawn anew
            Shown before;
            before.textures = instance.textures;
            before.keys = instance.keys;
            instance.textures.clear();
            instance.keys.clear();
            overrides.clear();
            int64_t needed = 0;
            for (const Display &display: instance.displays) {
                const StringName type = type_find(display.types);
                const StringName style = style_find(display.styles, type);
                if (type.is_empty() || style.is_empty()) {
                    continue;
                }
                Dictionary channel_inputs;
                for (const String &input: type_get_inputs(type)) {
                    const String channel = String(CHANNEL_PREFIX) + input;
                    if (instance.channels.has(channel)) {
                        channel_inputs[input] = String(instance.channels[channel]);
                    }
                }
                const Dictionary inputs = type_resolve(type, instance.context, channel_inputs);
                const bool spans = spanning.has(display.material);
                const int64_t copies = spans ? count : 1;
                const Ref<Texture2D> texture = texture_acquire(
                        type, style, inputs, Vector2i(display.size.x * static_cast<int32_t>(copies), display.size.y));
                if (texture.is_null()) {
                    continue;
                }
                instance.textures.push_back(texture);
                if (spans && texture_get_needed_width(texture) > 0) {
                    needed =
                            MAX(needed, static_cast<int64_t>(Math::ceil(
                                                static_cast<double>(texture_get_needed_width(texture)) /
                                                static_cast<double>(display.size.x))));
                }
                // one material for each texture, shared by the instances showing it
                const String key =
                        vformat("%d|%d|%d", display.material->get_rid().get_id(), texture->get_rid().get_id(), copies);
                DrawnMaterial *shared = drawn_materials.getptr(key);
                if (shared == nullptr) {
                    Ref<ShaderMaterial> material;
                    material.instantiate();
                    material->set_shader(display_shader);
                    material->set_shader_parameter(DRAWING_UNIFORM, texture);
                    const Ref<BaseMaterial3D> own = display.material;
                    if (own.is_valid()) {
                        material->set_shader_parameter(ALBEDO_UNIFORM, own->get_albedo());
                        material->set_shader_parameter(ROUGHNESS_UNIFORM, own->get_roughness());
                        material->set_shader_parameter(METALLIC_UNIFORM, own->get_metallic());
                        // a screen glowing as its model has it glows of the text drawn; a board
                        // painted only lit
                        material->set_shader_parameter(
                                GLOWING_UNIFORM, own->get_feature(BaseMaterial3D::FEATURE_EMISSION));
                        material->set_shader_parameter(EMISSION_UNIFORM, own->get_emission());
                        material->set_shader_parameter(EMISSION_ENERGY_UNIFORM, own->get_emission_energy_multiplier());
                    }
                    material->set_shader_parameter(COPY_COUNT_UNIFORM, static_cast<double>(copies));
                    material->set_shader_parameter(
                            STEP_UNIFORM, spans ? Vector3(spanning[display.material]) : Vector3());
                    shared = &drawn_materials.insert(key, DrawnMaterial{material, 0})->value;
                }
                shared->uses += 1;
                instance.keys.push_back(key);
                overrides[display.material] = shared->material;
            }
            _instance_release(before);
            instance.needed_count = needed;
            const int64_t wanted = fixed > 0 ? fixed : MAX(needed, int64_t(1));
            if (wanted == count) {
                break;
            }
            count = wanted;
        }
        models->instance_set_material_overrides(p_instance, overrides);
        // as many copies as the text needs, of a part whose count follows it
        const int64_t handed = fit ? instance.needed_count : 0;
        if (handed != instance.handed_count) {
            instance.handed_count = handed;
            models->instance_set_repeat_count(p_instance, handed);
        }
    }

} // namespace godot
