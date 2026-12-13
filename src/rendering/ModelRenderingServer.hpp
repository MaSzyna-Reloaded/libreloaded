#pragma once
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/hash_set.hpp>
#include <godot_cpp/templates/mutex.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/variant.hpp>

#include "scenery/SceneryModelPlacement.hpp"
#include "utils/RIDHash.hpp"
#include "utils/ReloadedProviderRegistry.hpp"

namespace godot {
    class ModelRenderingBackend;

    /* What draws the models of the world: a model loaded from a file, its instances placed, posed,
     * lit and picked by RID. It draws nothing itself - each model is the one of a backend, by the
     * backend's name (backend_register(); ModelData.rendering_backend), and an instance's calls are
     * forwarded to the backend that made it; a model of no backend named is the one of the project's
     * default (BACKEND_SETTING). The core draws vehicles, road traffic and what the player picks
     * through it. A part is a named piece of a model (a bogie, a wheel); the lights are the model's
     * own, by name. */
    class ModelRenderingServer : public Object {
            GDCLASS(ModelRenderingServer, Object)

        public:
            /// How an instance is drawn
            enum Instancer {
                /// RenderingServer instances, no nodes
                INSTANCER_OPTIMIZED,
                /// A node tree under the attached node
                INSTANCER_NODES,
                /// A node tree the editor may change
                INSTANCER_EDITABLE_NODES,
            };

            /// What an instance is: a scenery's, standing still, or one that moves
            enum InstanceKind {
                INSTANCE_KIND_STATIC,
                INSTANCE_KIND_DYNAMIC,
            };

            /// How often an instance's model reads the world's clock: never, as a minute passes (its
            /// clock.minute, clock.hour12, clock.hour24), as a second passes (clock.second), or every
            /// step of the simulation (a clip looping by its time)
            enum ClockRate {
                CLOCK_RATE_NONE,
                CLOCK_RATE_MINUTE,
                CLOCK_RATE_SECOND,
                CLOCK_RATE_STEP,
            };
            /// The world's channels of its clock, of the simulation's time of day, each with its part of
            /// the next unit: the second of the minute, the minute of the hour, the hour of 12 and of 24
            static constexpr const char *CLOCK_SECOND_CHANNEL = "clock.second";
            static constexpr const char *CLOCK_MINUTE_CHANNEL = "clock.minute";
            static constexpr const char *CLOCK_HOUR12_CHANNEL = "clock.hour12";
            static constexpr const char *CLOCK_HOUR24_CHANNEL = "clock.hour24";
            /// The hours a clock's dial goes round in (clock.hour12)
            static constexpr double HOURS_OF_A_DIAL = 12.0;
            /// How far from the camera an instance is told of the clock as it goes [m]: one beyond it,
            /// or hidden, is told at the next minute or second it is near
            static constexpr double CLOCK_DISTANCE = 300.0;

            /// The backend a model of no backend named is the one of, by its name
            static constexpr const char *BACKEND_SETTING = "reloaded/models/backend";
            /// The physics layers a model's collision shapes are on, by their role (the model format's
            /// `<object>.collision.body` and `.interior`): the outer volume, and what a person inside
            /// collides with
            static constexpr const char *BODY_LAYER_SETTING = "reloaded/physics/vehicle_body_layer";
            static constexpr const char *INTERIOR_LAYER_SETTING = "reloaded/physics/vehicle_interior_layer";
            static constexpr uint32_t DEFAULT_BODY_LAYER = 1U << 1U;
            static constexpr uint32_t DEFAULT_INTERIOR_LAYER = 1U << 2U;

            /// A light a backend has made in the RenderingServer (light_get_list()), its keys: the
            /// backend's name, the instance of the model it is of, the model's name, its name in the model,
            /// its RenderingServer.LightType, the scenario and the position it stands at there, whether it
            /// is shown now, whether it casts shadows, its energy and its range [m] as set
            static constexpr const char *LIGHT_BACKEND = "backend";
            static constexpr const char *LIGHT_INSTANCE = "instance";
            static constexpr const char *LIGHT_MODEL = "model";
            static constexpr const char *LIGHT_NAME = "light";
            static constexpr const char *LIGHT_TYPE = "type";
            static constexpr const char *LIGHT_SCENARIO = "scenario";
            static constexpr const char *LIGHT_POSITION = "position";
            static constexpr const char *LIGHT_VISIBLE = "visible";
            static constexpr const char *LIGHT_SHADOW = "shadow";
            static constexpr const char *LIGHT_ENERGY = "energy";
            static constexpr const char *LIGHT_RANGE = "range";

            static const char *instance_built_signal;
            /// A built instance has been cleared by its backend, and is not built until it is built again
            static const char *instance_cleared_signal;
            static const char *instance_freed_signal;
            static const char *instance_channels_changed_signal;

        private:
            static ModelRenderingServer *singleton;

            /// The registered backends, by name; each one unregisters before it goes
            ReloadedProviderRegistry backends{"model rendering backend"};
            /// glare_set_material(), handed to every backend, one registered later as well
            Ref<Material> glare_material;
            /// The backend BACKEND_SETTING names, once registered
            StringName default_backend;
            /// The backend each instance is drawn by, from its instance_created to its instance_freed
            RIDMap<ModelRenderingBackend *> instance_backends;
            /* The instances built now, and the ones hidden (instance_set_visible()) - what a segment
             * may meet (instance_find_nearest_hit()) */
            HashSet<RID> built_instances;
            HashSet<RID> hidden_instances;

            /* A part of an instance its model's data moves by a channel over a time
             * (ModelRenderingBackend::instance_get_part_controls()): where it stands now, on its way
             * to its channel's value */
            struct PartMotion {
                    StringName part;
                    StringName source;
                    double time = 0.0;
                    double default_value = 0.0;
                    double level = 0.0;
                    /* The curve of its moves (the control's easing, Math::ease()): 1 at an even pace */
                    double easing = 1.0;
                    /* The move it makes now: from where it stood to the value it goes to, and how far
                     * along it is, 0 to 1 */
                    double from = 0.0;
                    double to = 0.0;
                    double progress = 1.0;
            };
            /* An instance's parts turned over a time, and the channels it was given last
             * (instance_set_channels()); moving while one of them is not at its channel's value */
            struct InstanceMotion {
                    Vector<PartMotion> parts;
                    Dictionary channels;
                    bool moving = false;
            };
            /// Of the main thread: the parts of each instance given channels or built
            RIDMap<InstanceMotion> motions;
            /* The instances built since the last frame, whose parts are read again on the main thread:
             * a scenery's are built on the streaming's workers */
            HashSet<RID> motions_stale;
            Mutex motions_mutex;
            /* The instances reading the world's clock, by how often (ClockRate, CLOCK_RATE_MINUTE on):
             * told of it as their unit passes - only those near the camera and shown; the second the
             * clock was told of last */
            HashSet<RID> clock_listeners[CLOCK_RATE_STEP + 1];
            Mutex clock_mutex;
            bool clock_listening = false;
            int64_t clock_second = -1;
            /// The world's clock channels of the time of day `p_hours`
            static Dictionary _clock_channels(double p_hours);
            /// The instance listening to the clock as often as its model reads it, told of it at once
            void _clock_read(const RID &p_instance);
            void _clock_forget(const RID &p_instance);
            /// The simulation's clock followed while an instance listens to it, else not
            void _clock_listening_update();
            /// The listeners of `p_rate` near the camera and shown told of the clock
            void _clock_tell(ClockRate p_rate, const Dictionary &p_channels);
            void _on_time_of_day_changed();
            void _on_simulation_advanced(double p_seconds);
            /// Whether the parts are moved every frame, and the simulation's time of the last one
            bool animating = false;
            double animation_time = 0.0;
            /// The parts move by the simulation's time, as the cab's controls do (SimulationClock)
            void _set_animating(bool p_animating);
            void _animate();
            /// The instance's parts turned over a time, of its backend - where each stood kept
            void _motions_read(const RID &p_instance);

            ModelRenderingBackend *_get_backend(const StringName &p_provider) const;
            ModelRenderingBackend *_get_instance_backend(const RID &p_instance) const;
            void _on_instance_created(const RID &p_instance, const StringName &p_backend);
            void _on_instance_built(const RID &p_instance);
            void _on_instance_cleared(const RID &p_instance);
            void _on_instance_freed(const RID &p_instance);
            /// A model a scenery's streaming provider places (SceneryStreamingProvider.CONTENT_MODELS),
            /// registered with the backend it names
            RID _adopt_model(const Ref<SceneryModelPlacement> &p_placement, const RID &p_scenario);

        public:
            /// Registers its project settings with their defaults and hints as the library starts
            /// (initialize_libreloaded_module(), ReloadedProjectSetting)
            static void project_settings_register();

        protected:
            static void _bind_methods();

        public:
            static ModelRenderingServer *get_instance();

            ModelRenderingServer();
            ~ModelRenderingServer() override;

            /// A ModelRenderingBackend, by its ObjectID, draws the models of p_name from now on
            void backend_register(const StringName &p_name, uint64_t p_backend_id);
            /// The backend p_backend_id lets the name p_name go, its instances forgotten with it; refused - an
            /// error - when another backend is registered as p_name
            void backend_unregister(const StringName &p_name, uint64_t p_backend_id);
            /// The backend registered as p_name, by its ObjectID; 0 for none
            uint64_t backend_get(const StringName &p_name) const;
            PackedStringArray backend_get_list() const;
            /// The lights every backend has made in the RenderingServer for its instances, a Dictionary
            /// each (LIGHT_BACKEND...); none of the lights of the node trees built (INSTANCER_NODES): they
            /// are Light3D nodes of the tree
            TypedArray<Dictionary> light_get_list() const;

            /// The model of the name of p_provider's (the default backend for none), shared by every
            /// instance of it while it lives
            Ref<Resource> model_load(const StringName &p_provider, const String &p_name);
            /// The model named <backend>://<name> (ReloadedUri): the model_load() of the backend registered as its
            /// scheme, of its path; null - warned - for a name of no backend
            Ref<Resource> model_load_uri(const String &p_uri);
            /// The files of p_provider's model's materials read ahead, on the calling thread; what it
            /// returns holds them until the build has made the materials
            Variant material_preload(
                    const StringName &p_provider, const Ref<Resource> &p_model, const String &p_data_path,
                    const PackedStringArray &p_skins, int p_max_texture_size);

            /// An empty instance of p_provider's model
            RID instance_create(
                    const StringName &p_provider, const Ref<Resource> &p_model, Instancer p_instancer,
                    InstanceKind p_instance_kind);
            /// A placement of p_provider's model of the name, built only while the camera is within
            /// p_range_end of it (SceneryStreamingServer) and cleared when it leaves
            RID instance_register(
                    const StringName &p_provider, const String &p_name, const PackedStringArray &p_skins,
                    const Transform3D &p_transform, float p_range_begin, float p_range_end, const RID &p_scenario);
            /// instance_register() of the model named <backend>://<name> (model_load_uri()); an invalid RID - warned -
            /// for a name of no backend
            RID instance_register_uri(
                    const String &p_uri, const PackedStringArray &p_skins, const Transform3D &p_transform,
                    float p_range_begin, float p_range_end, const RID &p_scenario);
            void instance_free(const RID &p_instance);
            /// Builds (or builds again) what the instance draws; instance_built when done
            void instance_build(const RID &p_instance);
            void instance_set_options(
                    const RID &p_instance, const String &p_data_path, const PackedStringArray &p_skins,
                    const Array &p_exclude_node_names, bool p_force_alpha,
                    const TypedArray<NodePath> &p_force_alpha_part_paths, int p_max_texture_size,
                    bool p_low_poly_interior = false);
            void instance_set_scenario(const RID &p_instance, const RID &p_scenario);
            void instance_set_transform(const RID &p_instance, const Transform3D &p_transform);
            void instance_set_visible(const RID &p_instance, bool p_visible);
            /// The node a node tree is built under (INSTANCER_NODES), by its ObjectID
            void instance_attach_object_instance_id(const RID &p_instance, uint64_t p_id);
            /// Where the model sits in the attached node
            void instance_set_node_transform(const RID &p_instance, const Transform3D &p_transform);
            /// Builds the instance again with another instancer, keeping the RID and everything set on it
            void instance_set_instancer(const RID &p_instance, Instancer p_instancer);
            /// The bounds of every mesh of the model, in the model's space
            AABB instance_get_aabb(const RID &p_instance) const;
            /// Where the instance stands in its scenario
            Transform3D instance_get_transform(const RID &p_instance) const;

            bool instance_has_part(const RID &p_instance, const String &p_part) const;
            /// The part's transform in the model, without any pose
            Transform3D instance_get_part_transform(const RID &p_instance, const String &p_part) const;
            /// Poses parts, by name, on top of their own transform: {part: Transform3D}, kept across
            /// rebuilds; an empty transform takes a part back to rest
            void instance_set_part_poses(const RID &p_instance, const Dictionary &p_poses);
            /// The values of the channels the model's parts are driven by, as its data binds them
            /// (a wheel turned by an axle's angle): {channel: value}, kept across rebuilds; a part
            /// of a channel of no value stands as its data says. A part its data drives takes its
            /// pose of its channel alone, whatever instance_set_part_poses() sets for it
            void instance_set_channels(const RID &p_instance, const Dictionary &p_channels);
            /// The parts of the instance's model a player operates, {part: {caption, states, source,
            /// operation, target}}: its channel `source`, of `states` levels, and what operating it does
            /// to which part - names its vehicle defines (VehicleServer.interactive_part_operate())
            Dictionary instance_get_interactive_parts(const RID &p_instance) const;
            /// The channels the instance tells of itself, its backend their one author, {channel: value}:
            /// a light group's light.<light_id>, 1 while it is lit, 0 while it is not - set by none else
            Dictionary instance_get_own_channels(const RID &p_instance) const;
            /// The parts of the instance's model its data turns or shifts by a channel (the model
            /// format's rotation_control and translation_control), each {part, source, time, default}
            TypedArray<Dictionary> instance_get_part_controls(const RID &p_instance) const;
            /// What a model's lit lamp's glare is drawn with - its lights of the model format
            /// (light_control) - handed by the world that owns the environment; for the instances built
            /// from now on. A null material draws none
            void glare_set_material(const Ref<Material> &p_material);
            void instance_set_part_visible(const RID &p_instance, const String &p_part, bool p_visible);
            /// Draws the part with p_material instead of its own
            void instance_set_part_material_override(
                    const RID &p_instance, const String &p_part, const Ref<Material> &p_material);
            /// The self-illumination of the part and of everything under it; below 0 the instance's own
            void instance_set_part_emission_energy(const RID &p_instance, const String &p_part, float p_energy);
            /// The self-illumination of every emissive material of the instance
            void instance_set_emission_energy(const RID &p_instance, float p_energy);
            /// The render layers the instance is drawn on, as its backend draws them
            void instance_set_layer_mask(const RID &p_instance, uint32_t p_mask);
            /// The physics space the collision shapes of the instance's model are in, posed with its
            /// parts; an empty RID for none
            void instance_set_space(const RID &p_instance, const RID &p_space);
            /// How much smoke the emitters its model carries give, 0 none to 1 full
            void instance_set_smoke_intensity(const RID &p_instance, float p_intensity);
            /// The textures that replace the textures of the model's materials of a slot - a livery:
            /// by the slot's name, each a Dictionary of its "base_color", "orm" (occlusion, roughness,
            /// metalness) and "normal" Texture2D, any of them left out; a material takes them whose
            /// metadata "extras" names its slot "replacable_texture", as a glTF model's do
            void instance_set_replaceable_textures(const RID &p_instance, const Dictionary &p_textures);
            /// The painting of the model the instance is drawn in - one of the model's own colour sets
            /// (a glTF model's material variants), by its name; its default materials of an empty one.
            /// Replaceable textures apply over the painting's materials
            void instance_set_painting(const RID &p_instance, const StringName &p_painting);
            /// A painting given its materials ({the model's own material: its painted material}) in place of
            /// a painting of the model's - one an editor paints before it is written; none of an empty one.
            /// Replaceable textures and the material overrides (a display's) apply over them
            void instance_set_painting_materials(const RID &p_instance, const Dictionary &p_materials);
            /// How many times the model's part repeated - a platform's wall module, a fence's - is drawn
            /// in all, its end after the last copy (the model format's repeat); 0 as many as the model
            /// gives (its repeat_count)
            void instance_set_repeat_count(const RID &p_instance, int64_t p_count);
            /// The world's channels a model may read, the server tells them (its clock's): for an editor
            /// to offer them
            PackedStringArray world_get_channels() const;
            /// The materials of the instance's model, each once
            TypedArray<Material> instance_get_materials(const RID &p_instance) const;
            /// The instance's repeated part: the count it draws now, whether its count follows its
            /// display's text, the step its copies go by in the model's frame and the part's materials
            /// with that step in their meshes' frames (ModelRenderingBackend::instance_get_repeat())
            Dictionary instance_get_repeat(const RID &p_instance) const;
            /// The materials the instance draws in place of its model's own: {model's: drawn with}
            void instance_set_material_overrides(const RID &p_instance, const Dictionary &p_overrides);

            /// The model has the light, by name
            bool instance_has_light(const RID &p_instance, const String &p_light) const;
            /// The model's lights on or off, by name: {light: bool} - of a scene's model by a light's group
            /// (its light_id) or its node's path, over its mode
            void instance_set_lights_state(const RID &p_instance, const Dictionary &p_lights_state);
            /// The model's lights dimmed, by name: {light: bool}, by p_multiplier
            void
            instance_set_lights_dimmed(const RID &p_instance, const Dictionary &p_lights_dimmed, float p_multiplier);
            /// The model's lights' colours, by name: {light: Color}, over the colour each light carries
            void instance_set_lights_colors(const RID &p_instance, const Dictionary &p_lights_colors);
            /// The instance draws the SignallingServer signal head's lights, and frees it with them
            void instance_attach_signal_head(const RID &p_instance, const RID &p_signal_head);
            /// The instance the signal head is attached to (instance_attach_signal_head()); RID() for none
            RID signal_head_get_instance(const RID &p_signal_head) const;

            /// Drawn over the instance's own materials (an outline), none for nothing
            void instance_set_material_overlay(const RID &p_instance, const Ref<Material> &p_material);
            /// What is drawn over the instance's own materials, none for nothing
            Ref<Material> instance_get_material_overlay(const RID &p_instance) const;
            /// A per-instance uniform of the instance's shaders ("instance uniform"), on all its meshes -
            /// kept across a rebuild; null takes it off
            void instance_set_shader_parameter(const RID &p_instance, const StringName &p_name, const Variant &p_value);
            /// The instance's replaceable materials take the skins - in what is built, as it stands,
            /// with nothing built again
            void instance_set_skins(const RID &p_instance, const PackedStringArray &p_skins);
            /// The nearest hit of the segment on the instance's meshes: {position, distance}, empty for none
            Dictionary
            instance_intersect_segment(const RID &p_instance, const Vector3 &p_from, const Vector3 &p_to) const;
            /// The nearest hit of the segment on the meshes of the instance's part and its children - a
            /// part named as instance_has_part() takes it, or by its semantic_id - as
            /// instance_intersect_segment() gives it, empty for none
            Dictionary instance_part_intersect_segment(
                    const RID &p_instance, const StringName &p_part, const Vector3 &p_from, const Vector3 &p_to) const;
            /// Drawn over the materials of the instance's part and its children (an outline), none for
            /// nothing - one part of the instance at a time, the instance's own overlay drawn over all
            void instance_set_part_material_overlay(
                    const RID &p_instance, const StringName &p_part, const Ref<Material> &p_material);
            /// The part - named as instance_has_part() takes it, or by its semantic_id - turned by a channel
            /// as p_control says, the model format's rotation_control ({source, axis, scale, offset,
            /// default, limits}), in place of what its model says; kept across rebuilds
            void instance_set_part_rotation_control(
                    const RID &p_instance, const StringName &p_part, const Dictionary &p_control);
            /* The nearest of the built, visible instances the segment meets: { instance, distance }
             * as instance_intersect_segment() gives it, empty when it meets none. Only an instance
             * whose bounds the segment crosses is intersected; built instances are the ones near
             * the camera. */
            Dictionary instance_find_nearest_hit(const Vector3 &p_from, const Vector3 &p_to) const;
    };
} // namespace godot

VARIANT_ENUM_CAST(ModelRenderingServer::Instancer)
VARIANT_ENUM_CAST(ModelRenderingServer::InstanceKind)
VARIANT_ENUM_CAST(ModelRenderingServer::ClockRate)
