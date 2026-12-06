#pragma once

#include "rendering/DrawingTexture.hpp"
#include "utils/RIDHash.hpp"
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_material.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/vector2i.hpp>

namespace godot {
    /* The textures models' displays show, drawn as the game runs (the model format's display, 4.17):
     * what a display shows - a type, of named inputs and of a resolver filling them of the context an
     * instance is placed in, registered by the owner of that data - and how it is drawn - a style, a
     * Lua script of LuaTextureNode drawing the inputs (its variables, export_var()) into the texture,
     * registered by the application. A texture is drawn once for the same type, style, inputs and
     * size, and shared by every instance showing them (texture_acquire(), texture_release()) - the
     * wagons of one train show one. A type's data changed (type_refresh()) asks its instances to be
     * shown anew (type_changed).
     *
     * It shows the displays of the model instances of ModelRenderingServer: each display material of
     * an instance's model drawn with its texture - its type's inputs of the instance's context
     * (instance_set_context()), its channels display.<input> over them - through the display shader
     * the world hands (display_set_shader()), in place of the model's material
     * (ModelRenderingServer::instance_set_material_overrides()). A display of the repeated part spans
     * its copies: its texture as wide as all of them, each copy's slice picked by the shader of the
     * copy's number, and as many copies as its text needs where the model gives no count. */
    class DynamicTextureServer : public Object {
            GDCLASS(DynamicTextureServer, Object)

            static DynamicTextureServer *singleton;

            struct Type {
                    PackedStringArray inputs;
                    Callable resolver;
            };
            /* A style: its script, and the types it draws */
            struct Style {
                    String script_path;
                    PackedStringArray types;
            };
            /* A texture drawn: its drawing node (a LuaTextureNode), how many instances show it and the
             * width its picture needs, as its script measured it */
            struct Drawn {
                    Ref<DrawingTexture> texture;
                    ObjectID node;
                    int64_t uses = 0;
                    int32_t needed_width = 0;
            };
            HashMap<StringName, Type> types;
            HashMap<StringName, Style> styles;
            HashMap<String, Drawn> drawn;
            /* A model's material of a display: its types and styles by name, the most particular first,
             * and the size of its texture - of each copy's of a part repeated [px] */
            struct Display {
                    Ref<Material> material;
                    PackedStringArray types;
                    PackedStringArray styles;
                    Vector2i size;
            };
            /* A model instance's displays and what it shows them of: its context, its channels
             * display.*, whether it is built, the count its text needs and the count handed for it (0
             * of none), and the textures and materials it shows now */
            struct Shown {
                    bool read = false;
                    bool built = false;
                    Vector<Display> displays;
                    Variant context;
                    Dictionary channels;
                    int64_t needed_count = 0;
                    int64_t handed_count = 0;
                    Vector<Ref<Texture2D>> textures;
                    PackedStringArray keys;
            };
            /* A display's material drawn, shared by the instances showing the same, and how many do */
            struct DrawnMaterial {
                    Ref<ShaderMaterial> material;
                    int64_t uses = 0;
            };
            RIDMap<Shown> shown;
            HashMap<String, DrawnMaterial> drawn_materials;
            Ref<Shader> display_shader;
            /// The model instances are followed (display_set_shader())
            bool instances_followed = false;

            static PackedStringArray _names(const Variant &p_names);
            void _instance_refresh(const RID &p_instance);
            void _instance_release(Shown &p_shown);
            void _on_instance_built(const RID &p_instance);
            void _on_instance_cleared(const RID &p_instance);
            void _on_instance_freed(const RID &p_instance);
            void _on_instance_channels_changed(const RID &p_instance, const Dictionary &p_channels);
            /* The node the drawing nodes run under, in the main loop's root */
            ObjectID holder;

            Node *_holder();
            static String
            _key(const StringName &p_type, const StringName &p_style, const Dictionary &p_inputs,
                 const Vector2i &p_size);

        protected:
            static void _bind_methods();

        public:
            static const char *type_changed_signal;
            /// A display's texture of no size given [px]
            static constexpr int32_t DEFAULT_WIDTH = 256;
            static constexpr int32_t DEFAULT_HEIGHT = 64;

            static DynamicTextureServer *get_instance();
            DynamicTextureServer();
            ~DynamicTextureServer() override;

            /// A display's type: its inputs by name, and the resolver filling them of a context
            /// (`resolver(context) -> Dictionary`, by the inputs' names)
            void type_register(const StringName &p_type, const PackedStringArray &p_inputs, const Callable &p_resolver);
            void type_unregister(const StringName &p_type);
            PackedStringArray type_get_list() const;
            /// The first of the names registered as a type - a display names its type and the more
            /// general ones after it, as a class list does - empty of none
            StringName type_find(const PackedStringArray &p_names) const;
            PackedStringArray type_get_inputs(const StringName &p_type) const;
            /// The inputs of the type for the context, overridden by `p_overrides` of the same names
            Dictionary
            type_resolve(const StringName &p_type, const Variant &p_context, const Dictionary &p_overrides) const;
            /// The type's data changed: its instances shown anew (type_changed)
            void type_refresh(const StringName &p_type);

            /// A style of drawing: the Lua script drawing a display's inputs, its fonts beside it, and
            /// the types whose inputs it draws
            void
            style_register(const StringName &p_style, const String &p_script_path, const PackedStringArray &p_types);
            void style_unregister(const StringName &p_style);
            PackedStringArray style_get_list() const;
            /// The first of the names registered as a style drawing the type, empty of none
            StringName style_find(const PackedStringArray &p_names, const StringName &p_type) const;
            PackedStringArray style_get_types(const StringName &p_style) const;

            /// The texture of the inputs drawn in the style at the size, drawn once and shared; null of a
            /// style not registered. Each texture acquired is released (texture_release()) as it is no
            /// longer shown
            Ref<Texture2D> texture_acquire(
                    const StringName &p_type, const StringName &p_style, const Dictionary &p_inputs,
                    const Vector2i &p_size);
            void texture_release(const Ref<Texture2D> &p_texture);
            /// The width the texture's picture needs at its height [px], as its style measured what it
            /// draws (DrawingServer::drawing_get_needed_width()); 0 of none told
            int32_t texture_get_needed_width(const Ref<Texture2D> &p_texture) const;

            /// The shader the models' displays are drawn with, the world's; none draws none
            void display_set_shader(const Ref<Shader> &p_shader);
            /// What a model instance is shown in, handed by its owner - a vehicle's RID, a placed
            /// model's {station, platform, track} - its displays' inputs filled of it
            void instance_set_context(const RID &p_instance, const Variant &p_context);
    };
} // namespace godot
