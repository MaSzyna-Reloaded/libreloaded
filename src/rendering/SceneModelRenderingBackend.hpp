#pragma once

#include "macros.hpp"
#include "rendering/ModelRenderingBackend.hpp"
#include "rendering/SmokeSource.hpp"
#include "utils/RIDHash.hpp"
#include <godot_cpp/classes/animation.hpp>

#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/shape3d.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/hash_set.hpp>
#include <godot_cpp/templates/vector.hpp>

namespace godot {
    /* Godot's scenes as models (ModelRenderingServer's backend NAME): a model is a PackedScene by its
     * path (a .tscn, a .scn, a .glb or a .gltf - imported, or read as it is: model_load()) - in its
     * model_dir, of one given (a backend of a folder's own files, registered under a name of its own) -,
     * a part is a node of it by its path from the scene's
     * root ("Bogie_A/Axle_A1"), or by its name alone where no other node has it. An instance draws
     * the scene's meshes with RenderingServer instances (INSTANCER_OPTIMIZED) or as the scene's own
     * nodes under the attached node (INSTANCER_NODES); a streamed placement (instance_register()) is
     * built while the camera is in its range (SceneryStreamingServer). Its models have no lights, no
     * skins and no materials read ahead: has_light() is false for every one, a signal head attached
     * draws nothing and goes with the instance. A material whose metadata "extras" - a glTF
     * material's - names a slot of replaceable textures ("replacable_texture") takes the textures
     * of its slot (instance_set_replaceable_textures()). */
    class SceneModelRenderingBackend : public ModelRenderingBackend {
            GDCLASS(SceneModelRenderingBackend, ModelRenderingBackend)

        public:
            /// The name it is registered with in ModelRenderingServer (ModelData.rendering_backend)
            static constexpr const char *NAME = "scene";
            /// When a sound plays of its channel (the model format's sound_control.play): always, never,
            /// while its value is not 0 (as loud as it), while it is 0, once as it rises of 0 (as loud as
            /// it is then), once as it falls to 0 (as loud as it was) - "nonzero" of none given
            static constexpr const char *PLAY_ALWAYS = "always";
            static constexpr const char *PLAY_NEVER = "never";
            static constexpr const char *PLAY_NONZERO = "nonzero";
            static constexpr const char *PLAY_ZERO = "zero";
            static constexpr const char *PLAY_RISING = "rising";
            static constexpr const char *PLAY_FALLING = "falling";
            /// A light group's channel, of its light_id after this: 1 while it is lit, 0 while it is not, as
            /// the backend lights it - of its channel or of the light of the surroundings; a sound plays of it
            static constexpr const char *LIGHT_CHANNEL_PREFIX = "light.";
            /// A static instance's lights - a scenery's lamp, an asset's - as bright as their energy times
            /// this, a street lamp of 1300 cd lighting the platform 10 m below, and lighting the volumetric
            /// fog by this much, as libmaszyna's scenery lamps; a dynamic one's - a vehicle's - as its
            /// model gives them
            static constexpr const char *SCENERY_LIGHT_ENERGY_SETTING = "reloaded/scenery/lights/energy";
            static constexpr double DEFAULT_SCENERY_LIGHT_ENERGY = 30.0;
            static constexpr const char *SCENERY_LIGHT_VOLUMETRIC_FOG_ENERGY_SETTING =
                    "reloaded/scenery/lights/volumetric_fog_energy";
            static constexpr double DEFAULT_SCENERY_LIGHT_VOLUMETRIC_FOG_ENERGY = 4.0;

            static void project_settings_register();
            /// The layers an instance is drawn on until it is given others: Godot's, the first
            static constexpr uint32_t DEFAULT_LAYER_MASK = 1;

        private:
            /* One mesh of a model: the nodes from the scene's root down to it (their paths from the
             * root and their own transforms), so a pose of any of them moves it; the distances from
             * the camera it is drawn within and its box, as its node has them (a level of detail of
             * the model) */
            struct MeshPart {
                    Ref<Mesh> mesh;
                    Vector<StringName> path_names;
                    Vector<Transform3D> path_transforms;
                    float visibility_range_begin = 0.0F;
                    float visibility_range_end = 0.0F;
                    float visibility_range_begin_margin = 0.0F;
                    float visibility_range_end_margin = 0.0F;
                    RenderingServer::VisibilityRangeFadeMode visibility_range_fade_mode =
                            RenderingServer::VISIBILITY_RANGE_FADE_DISABLED;
                    /* The box its node gives it in place of its mesh's own, none of no size: where its
                     * distance from the camera is measured from, its levels' one point */
                    AABB custom_aabb;
                    /* The mesh it is drawn only while that one is hidden for being near (its node's
                     * visibility_parent, Godot's HLOD), by its path from the root; none of none */
                    StringName visibility_parent;
                    /* The materials of its surfaces in each of the model's paintings, by the
                     * painting's name: {painting: {surface: Material}} (GltfMaterialsVariants) */
                    Dictionary paintings;
            };

            /* One collision shape of a model: the nodes from the scene's root down to its shape's node,
             * as a mesh's (MeshPart), so that it is posed as the meshes of its part are; the physics
             * layer of its body's role (ModelRenderingServer.BODY_LAYER_SETTING, .INTERIOR_...) */
            /* A sound played by a channel (the model format's sound_control on the node of its
             * KHR_audio_emitter, GltfAudioEmitters): the node, its channel, its value before it is set,
             * when it plays (PLAY_ALWAYS...; empty of a sound of no channel), its players of gnd-sfx as
             * they are made (_build()), each whether its source loops */
            struct SoundPlayer {
                    ObjectID player;
                    bool looped = false;
            };
            struct SoundControl {
                    StringName part;
                    StringName channel;
                    double default_value = 1.0;
                    String play;
                    Vector<SoundPlayer> players;
                    /* Its node's sounds as GltfAudioEmitters read them (SOUNDS_META), and the nodes from the
                     * scene's root down to it, its players placed of them where the instance has no nodes */
                    Array sounds;
                    Vector<StringName> path_names;
                    Vector<Transform3D> path_transforms;
            };
            /* A sound's channel's value as it was last played of, and whether it was on of it */
            struct SoundState {
                    double level = 0.0;
                    bool on = false;
            };
            /* An emitter of the model (the format's smoke_source): the nodes from the scene's root down
             * to its node, as a mesh's (MeshPart), the particles it gives, the material it is drawn
             * with - by its id, a library's (SmokeServer.smoke_material_set_sprite()) - and the
             * channel its rate is times, of its level of none */
            struct EmitterControl {
                    Vector<StringName> path_names;
                    Vector<Transform3D> path_transforms;
                    Ref<SmokeSource> source;
                    StringName material;
                    StringName channel;
                    double default_value = 1.0;
            };

            /* A reflection probe of the model (the format's reflection_probe): the nodes from the
             * scene's root down to its node, as a mesh's (MeshPart), its box about the node [m],
             * whether it is an interior's (no sky), projected onto its box, captured once or always */
            struct ProbeControl {
                    StringName part;
                    Vector<StringName> path_names;
                    Vector<Transform3D> path_transforms;
                    Vector3 size;
                    bool interior = true;
                    bool box_projection = true;
                    bool update_always = false;
            };

            struct ShapePart {
                    Ref<Shape3D> shape;
                    Vector<StringName> path_names;
                    Vector<Transform3D> path_transforms;
                    uint32_t layer = 0;
            };

            /* A node moved by a channel's value, as its glTF extras' rotation_control or
             * translation_control says: turned about its own axis, or shifted along it, by the value
             * times the scale plus the offset [rad or m], within the limits where it has them; the
             * default for a channel of no value */
            /* A node shown or hidden by a channel (the model format's visibility_control): shown while
             * the channel equals the value given, else while the channel is true; as the model has it
             * till the channel has a value */
            struct VisibilityControl {
                    StringName part;
                    StringName source;
                    bool has_equals = false;
                    Variant equals;
            };
            struct PartControl {
                    StringName part;
                    StringName source;
                    Vector3 axis;
                    /* Shifted along its axis (translation_control), else turned about it */
                    bool translation = false;
                    /* Its time from one end to the other [s] - ModelRenderingServer moves it so; 0 at once */
                    double time = 0.0;
                    double scale = 1.0;
                    double offset = 0.0;
                    double default_value = 0.0;
                    /* The curve of its moves over its time (Math::ease()): 1 at an even pace */
                    double easing = 1.0;
                    bool limited = false;
                    double limit_min = 0.0;
                    double limit_max = 0.0;
            };

            /* How a light or a lens is lit (the model format's light_mode, 4.6): by its channel - else
             * always - below its threshold of the light of the surroundings, so within its hours of the
             * day too (past midnight too), or blinking, of the simulation's time: on for a share of each
             * period; whether its node gives a mode, its group's taken of none */
            enum LightMode { LIGHT_MODE_MANUAL, LIGHT_MODE_DAYLIGHT, LIGHT_MODE_HOURS, LIGHT_MODE_BLINK };
            struct LightTiming {
                    LightMode mode = LIGHT_MODE_MANUAL;
                    bool declared = false;
                    double threshold = DEFAULT_LIGHT_THRESHOLD;
                    double hours_from = 0.0;
                    double hours_to = HOURS_OF_DAY;
                    double blink_period = DEFAULT_BLINK_PERIOD;
                    double blink_ratio = DEFAULT_BLINK_RATIO;
            };
            static constexpr double DEFAULT_LIGHT_THRESHOLD = 0.325;
            static constexpr double HOURS_OF_DAY = 24.0;
            static constexpr double DEFAULT_BLINK_PERIOD = 1.0;
            static constexpr double DEFAULT_BLINK_RATIO = 0.5;
            /* A node's light mode of its extras (light_mode, light_threshold, light_hours, light_blink) */
            static LightTiming _timing_of(const Dictionary &p_extras);
            /* The mode of its name; `p_default` of an unknown one */
            static LightMode _mode_of(const Variant &p_name, LightMode p_default);

            /* A light of the model, dimmed by a channel's value as its glTF extras' light_control says:
             * its own energy times the value - off at 0 - the default for a channel of no value; one of
             * a group of lights (its light_id, the model format's) and no channel of its own lit with
             * its group - of the channel of the group's light or light layer, else, of a group lit by
             * the light of the surroundings, the hours or the blinking of its group's mode (a light's or a
             * layer's light_mode); one of no group lit in its own mode. A lens of a light (extras' light_id
             * naming the light's node, its semantic_id or the light_id the light has too) lit of the same channel */
            struct LightControl {
                    StringName part;
                    StringName source;
                    double default_value = 0.0;
                    float energy = 0.0F;
                    /* Its glare's: the nodes down to it (MeshPart's), its colour, the cosine of its
                     * spot's edge (-1 of a point light) */
                    Vector<StringName> path_names;
                    Vector<Transform3D> path_transforms;
                    Color color;
                    float cos_outer = -1.0F;
                    /* Whether it has a glare (its extras' light_glare, true of none) */
                    bool glare = true;
                    /* Its group (its light_id), and how it is lit (its mode, else its group's) */
                    StringName group;
                    LightTiming timing;
                    /* What it is drawn as optimized, as its node has it: its type (a directional one is not
                     * drawn), its parameters (Light3D's, by their index), its shadows, an area light's
                     * rectangle and whether its energy is kept whatever its size */
                    RenderingServer::LightType type = RenderingServer::LIGHT_OMNI;
                    Vector<float> params;
                    bool shadow = false;
                    Vector2 area_size;
                    bool area_normalize_energy = true;
            };
            /* Which state of its light a lens's mesh is (the model format's light_state): drawn always,
             * dimmed by the light's level, or only while it is lit, or only while it is not */
            enum LightState { LIGHT_STATE_ANY, LIGHT_STATE_ON, LIGHT_STATE_OFF };
            /* A transform track of a clip: the part it moves, by its path, and its track */
            struct ClipTrack {
                    StringName part;
                    int32_t track = 0;
                    Animation::TrackType type = Animation::TYPE_POSITION_3D;
            };
            /* A clip played by a channel (the model format's playback, 4.9): of a position - the channel's
             * value within `input` is the clip's time within `time` - or looping while the channel is
             * true, `speed` times the simulation's time; the parts it moves of its transform tracks */
            struct ClipControl {
                    Ref<Animation> animation;
                    bool loop = false;
                    StringName source;
                    double input_from = 0.0;
                    double input_to = 1.0;
                    double time_from = 0.0;
                    double time_to = 0.0;
                    double default_value = 0.0;
                    double speed = 1.0;
                    Vector<ClipTrack> tracks;
            };
            /* A lens dimmed by a channel - its own light_control's, or its light's - or, of none, lit while
             * the light of the surroundings is below its threshold (the model format's light_threshold) if
             * it or its group says so (light_mode), else lit always */
            struct LensControl {
                    StringName part;
                    StringName source;
                    double default_value = 0.0;
                    LightState state = LIGHT_STATE_ANY;
                    /* How it is lit (its mode, else its group's) */
                    LightTiming timing;
                    /* Its group (its light_id) */
                    StringName group;
            };

            /* A model's parts repeated (the model format's repeat): its middle part, by its path,
             * drawn `count` times in all - copies after its own along its step (its repeat_pitch
             * along its repeat_axis, in the model's frame) - and its end part, by its path, moved
             * after the last copy; the count the model gives (repeat_count). None of a model of no
             * middle part or no step */
            struct RepeatControl {
                    StringName middle;
                    StringName end;
                    Vector3 step;
                    int64_t count = 1;
                    /// Its count follows the text of its display (repeat_fit)
                    bool fit = false;
            };
            struct InstanceData {
                    Ref<PackedScene> model;
                    /* The change of its model it was read of (_model_follow()) */
                    uint64_t model_version = 0;
                    Instancer instancer = ModelRenderingServer::INSTANCER_OPTIMIZED;
                    /// A dynamic instance moves: it takes the GI without being baked into it
                    InstanceKind instance_kind = ModelRenderingServer::INSTANCE_KIND_STATIC;
                    RID scenario;
                    Transform3D transform;
                    Transform3D node_transform;
                    bool visible = true;
                    ObjectID attached_id;
                    Dictionary part_poses;
                    /* instance_set_channels(), the nodes of its model they turn (_read_model()), and
                     * their poses of them (_pose_channels()), in place of part_poses' */
                    Dictionary channels;
                    Vector<PartControl> part_controls;
                    /* Its nodes shown or hidden by channels (_read_model()), and whether each is shown of
                     * its channel's value (_pose_channels()) - none of a channel of no value yet */
                    Vector<VisibilityControl> visibility_controls;
                    HashMap<StringName, bool> channel_visible;
                    /* Its clips played by channels (_read_model()), posing their parts (_pose_channels()) */
                    Vector<ClipControl> clip_controls;
                    /* How often its model reads the world's clock (_read_model()), and the world's channels
                     * it reads where its own give none (instance_set_world_channels()) */
                    ModelRenderingServer::ClockRate clock_rate = ModelRenderingServer::CLOCK_RATE_NONE;
                    Dictionary world_channels;
                    /* Its lights forced on or off (instance_set_lights_state()), by their group (light_id) or
                     * their node's path: {name: bool}, over the level their mode gives them, a light's and
                     * its lenses' alike */
                    Dictionary lights_state;
                    /* instance_set_part_rotation_control(): the rotation_control of a part, by its name as
                     * set, in place of its model's - kept across rebuilds */
                    Dictionary rotation_overrides;
                    HashMap<StringName, Transform3D> channel_poses;
                    /* instance_set_part_levels(): where a part turned by a channel stands, in place of
                     * its channel's value, by its path */
                    HashMap<StringName, double> part_levels;
                    /* The parts a player operates (the model format's interaction), by their semantic_id
                     * or else their path: {caption, states, source, operation, target} */
                    Dictionary interactive_parts;
                    /* The lights and the lenses the channels dim (_read_model()), and their levels of
                     * them (_pose_channels()): a light's energy and a lens's emission times its level */
                    Vector<LightControl> light_controls;
                    Vector<LensControl> lens_controls;
                    /* Its emitters (_read_model()), a SmokeServer emitter each once built, by their order */
                    Vector<EmitterControl> emitter_controls;
                    /* Its sounds the channels play (_read_model()), drawn as nodes */
                    Vector<SoundControl> sound_controls;
                    /* Each sound's state as it was last played of (_apply_sounds()), by its node: its
                     * channel's changes told of it */
                    HashMap<StringName, SoundState> sound_states;
                    Vector<RID> emitters;
                    HashMap<StringName, float> light_levels;
                    HashMap<StringName, float> lens_levels;
                    /* Each light group's level, its channel LIGHT_CHANNEL_PREFIX + its light_id: the most
                     * lit of its lights and lenses (_pose_channels()), the backend its one author */
                    HashMap<StringName, float> group_levels;
                    /* The lenses of a state of their light by their parts (_read_model()), drawn only
                     * in that state (_is_part_visible()) */
                    HashMap<StringName, LightState> lens_states;
                    /* The lit lamps' glares, one a light of light_control: built optimized, a
                     * RenderingServer instance each; built as nodes, a mesh under the light's node -
                     * both by the lights' order */
                    Vector<RID> glare_instances;
                    Vector<ObjectID> glare_nodes;
                    /* Its lights built optimized, a RenderingServer light and an instance of it each, by the
                     * lights' order (none of a directional one); built as nodes, the scene's own */
                    Vector<RID> lights;
                    Vector<RID> light_instances;
                    /* Its reflection probes (_read_model()); built optimized, a RenderingServer probe and
                     * an instance of it each; built as nodes, a ReflectionProbe under the probe's node */
                    Vector<ProbeControl> probe_controls;
                    Vector<RID> probes;
                    Vector<RID> probe_instances;
                    Vector<ObjectID> probe_nodes;
                    HashMap<StringName, bool> part_visible;
                    HashMap<StringName, Ref<Material>> part_materials;
                    HashMap<StringName, float> part_emission;
                    float emission_energy = -1.0F;
                    uint32_t layer_mask = DEFAULT_LAYER_MASK;
                    Ref<Material> overlay;
                    /* instance_set_part_material_overlay(): the part, as it was named, and what is drawn
                     * over it */
                    StringName overlay_part;
                    Ref<Material> part_overlay;
                    /* Its parts repeated (_read_model()), the count the instance draws in place of the
                     * model's (instance_set_repeat_count(), 0 of none), and the copies of its middle
                     * part's meshes once built: a multimesh and an instance of it each, by the mesh's
                     * index among the meshes */
                    RepeatControl repeat;
                    int64_t repeat_count = 0;
                    Vector<RID> repeat_multimeshes;
                    Vector<RID> repeat_instances;
                    Vector<int> repeat_meshes;
                    /* The mesh each multimesh of the copies is drawn of: the middle part's own, else a
                     * copy of it in the materials it is drawn with now, kept as long as it is drawn */
                    Vector<Ref<Mesh>> repeat_drawn_meshes;
                    /* instance_set_replaceable_textures(), and the model's materials of their slots
                     * with them, by the material each is of (_replace_materials()) */
                    Dictionary replaceable_textures;
                    /* instance_set_painting(): the model's painting it is drawn in, its own
                     * materials of none */
                    StringName painting;
                    /* instance_set_painting_materials(): the painted material of each of the
                     * model's own, by its own's RID - over a painting of the model's */
                    RIDMap<Ref<Material>> painting_materials;
                    RIDMap<Ref<Material>> replaced_materials;
                    /* The materials it draws in place of its model's own, by the model's
                     * (instance_set_material_overrides()), over a slot's */
                    RIDMap<Ref<Material>> material_overrides;
                    /* The materials its optimized render instances are drawn with, kept as long as
                     * they are: a render instance holds only a material's RID (_apply()) */
                    Vector<Ref<Material>> drawn_materials;
                    /* Per-instance uniforms of its shaders (instance_set_shader_parameter()) */
                    Dictionary shader_parameters;
                    RID signal_head;
                    /// A streamed placement: its stream, and the model's path it loads when built
                    RID stream_rid;
                    String model_path;
                    bool built = false;
                    /// What the model is: its meshes and its parts' own transforms, in their parent's
                    /// space and in the model's (_read_model())
                    Vector<MeshPart> meshes;
                    HashMap<StringName, Transform3D> part_local_transforms;
                    HashMap<StringName, Transform3D> part_model_transforms;
                    /// The parts the model hides itself (its KHR_node_visibility): hidden while
                    /// instance_set_part_visible() tells nothing of them
                    HashSet<StringName> part_model_hidden;
                    /// A part named by its name alone: the path of the one node of that name; an
                    /// empty path for a name more nodes have
                    HashMap<StringName, StringName> part_paths;
                    /// What it draws, built optimized: one RenderingServer instance a mesh; built as
                    /// nodes: the scene's root under the attached node
                    Vector<RID> render_instances;
                    /// Its model's collision shapes (_read_model()), a kinematic PhysicsServer3D body
                    /// each once built, in the space set (instance_set_space())
                    Vector<ShapePart> shapes;
                    Vector<RID> bodies;
                    RID space;
                    ObjectID root_id;
            };

            RIDMap<InstanceData> instances;
            /* glare_set_material(), and the quad every glare is drawn on */
            Ref<Material> glare_material;
            Ref<QuadMesh> glare_mesh;
            int stream_owner = -1;
            /* The folder its models' names are paths in; none - a name is a path itself */
            String model_dir;
            /* How many times each model read was changed (its Resource changed signal), by its id: an
             * instance of a model changed since it was read is read again as it is built */
            HashMap<uint64_t, uint64_t> model_versions;

            static void _read_model(InstanceData &p_instance);
            /* A light's or a lens's level of its mode - its group's placed one (the channel
             * light_mode.<light_id>) over its own - of its channel's value `p_manual` of the manual one */
            static float _timed_level(
                    const InstanceData &p_instance, const LightTiming &p_timing, const StringName &p_group,
                    float p_manual);
            /* A light's or a lens's level `p_level` of its mode, forced on (1) or off (0) by its group or
             * its node's path (lights_state) */
            static float _forced_level(
                    const InstanceData &p_instance, const StringName &p_group, const StringName &p_part, float p_level);
            static int64_t _repeat_count(const InstanceData &p_instance);
            static Vector3 _repeat_end_shift(const InstanceData &p_instance);
            /* The lights of a group of no channel of their own given their group's: of its light of a
             * channel, else of its layer's own light_control; of none lit by the light of the
             * surroundings below their threshold, else their layer's (p_root the model's scene) */
            static void _light_groups_resolve(Node *p_root, InstanceData &p_instance);
            void _model_follow(InstanceData &p_instance);
            void _on_model_changed(uint64_t p_model);
            static void _replace_materials(InstanceData &p_instance);
            /* The material of the mesh's surface in the instance's painting; null of none */
            static Ref<Material>
            _get_painting_material(const InstanceData &p_instance, const MeshPart &p_mesh, int p_surface);
            static StringName _part_path(const InstanceData &p_instance, const StringName &p_part);
            static void _read_node(
                    const Node *p_node, const Vector<StringName> &p_names, const Vector<Transform3D> &p_transforms,
                    InstanceData &p_instance);
            static bool _pose_channels(InstanceData &p_instance);
            void _on_light_level_changed(double p_light_level);
            /* The players of a sound's node (GltfAudioEmitters.SOUND_NODE_NAME and those numbered after) */
            /* A part's control of a rotation_control's or a translation_control's extras (the model
             * format's), none of no source or axis - a pure reading of the extras, of no state */
            static bool _part_control_read(const Dictionary &p_control, PartControl &p_part_control);
            /* A part a player operates of a node's extras (the model format's interaction), driven by
             * p_source, standing at p_default of no value of it - none of no interaction */
            static void _interaction_read(
                    const Dictionary &p_extras, const StringName &p_source, double p_default, const StringName &p_part,
                    InstanceData &p_instance);
            void _apply_emitters(const InstanceData &p_instance) const;
            void _apply_sounds(InstanceData &p_instance) const;
            /* Its reflection probes captured once captured anew - its lights changed, what they show
             * too */
            static void _probes_capture(const InstanceData &p_instance);
            static Transform3D _get_part_pose(const InstanceData &p_instance, const StringName &p_part);
            static double _get_channel(const InstanceData &p_instance, const StringName &p_channel, double p_default);
            /// A channel's value as its owner sets it, else as the world does, else `p_default`
            static Variant
            _channel_value(const InstanceData &p_instance, const StringName &p_channel, const Variant &p_default);
            /// The clips of the model's players played by channels, and how often the model reads the clock
            static void _read_clips(Node *p_root, InstanceData &p_instance);
            static Transform3D _get_path_transform(
                    const InstanceData &p_instance, const Vector<StringName> &p_names,
                    const Vector<Transform3D> &p_transforms);
            Node3D *_get_root(const InstanceData &p_instance) const;
            /* Where the players of an instance of no nodes stand in the tree: one node of the backend's
             * under the scene tree's root, made the first time */
            Node3D *_sound_holder();
            ObjectID sound_holder;
            static bool _is_path_visible(const InstanceData &p_instance, const Vector<StringName> &p_names);
            /* What a light's energy is drawn times: a static instance's (a scenery's lamp) the scenery's
             * brightness (SCENERY_LIGHT_ENERGY_SETTING), 1 of another */
            static float _light_energy_scale(const InstanceData &p_instance);
            /* What is drawn over the mesh: the instance's overlay, else its part's of the part it is of */
            Ref<Material> _get_mesh_overlay(const InstanceData &p_instance, const MeshPart &p_mesh) const;
            /* The nearest hit of the segment on the instance's visible meshes, posed - of the part at
             * p_part_path and its children only, of all for an empty one */
            Dictionary _intersect_meshes(
                    const InstanceData &p_instance, const StringName &p_part_path, const Vector3 &p_from,
                    const Vector3 &p_to) const;
            static bool _is_part_visible(const InstanceData &p_instance, const StringName &p_part);
            /* Whether a mesh is of a light layer (a lens): shown, hidden and dimmed by its light as the
             * simulation runs */
            static bool _is_lens(const InstanceData &p_instance, const MeshPart &p_mesh);
            Ref<Material>
            _get_surface_material(const InstanceData &p_instance, const MeshPart &p_mesh, int p_surface) const;
            void _apply(InstanceData &p_instance) const;
            void _apply_poses(InstanceData &p_instance) const;
            void _clear(InstanceData &p_instance);
            void _stream_build(const RID &p_instance, const Variant &p_preloaded);
            void _stream_clear(const RID &p_instance);

        protected:
            static void _bind_methods();

        public:
            SceneModelRenderingBackend();
            ~SceneModelRenderingBackend() override;

            /// The folder its models' names are paths in (a world's own files, its backend registered under a
            /// name of its own); none - a name is a path itself
            MAKE_GS(String, model_dir);

            Ref<Resource> model_load(const String &p_name) override;
            Variant material_preload(
                    const Ref<Resource> &p_model, const String &p_data_path, const PackedStringArray &p_skins,
                    int p_max_texture_size) override;
            RID
            instance_create(const Ref<Resource> &p_model, Instancer p_instancer, InstanceKind p_instance_kind) override;
            RID instance_register(
                    const String &p_name, const PackedStringArray &p_skins, const Transform3D &p_transform,
                    float p_range_begin, float p_range_end, const RID &p_scenario) override;
            void instance_free(const RID &p_instance) override;
            void instance_build(const RID &p_instance) override;
            void instance_set_options(
                    const RID &p_instance, const String &p_data_path, const PackedStringArray &p_skins,
                    const Array &p_exclude_node_names, bool p_force_alpha,
                    const TypedArray<NodePath> &p_force_alpha_part_paths, int p_max_texture_size,
                    bool p_low_poly_interior) override;
            void instance_set_scenario(const RID &p_instance, const RID &p_scenario) override;
            void instance_set_transform(const RID &p_instance, const Transform3D &p_transform) override;
            void instance_set_visible(const RID &p_instance, bool p_visible) override;
            void instance_attach_object_instance_id(const RID &p_instance, uint64_t p_id) override;
            void instance_set_node_transform(const RID &p_instance, const Transform3D &p_transform) override;
            void instance_set_instancer(const RID &p_instance, Instancer p_instancer) override;
            AABB instance_get_aabb(const RID &p_instance) const override;
            Transform3D instance_get_transform(const RID &p_instance) const override;
            bool instance_has_part(const RID &p_instance, const String &p_part) const override;
            Transform3D instance_get_part_transform(const RID &p_instance, const String &p_part) const override;
            void instance_set_part_poses(const RID &p_instance, const Dictionary &p_poses) override;
            void instance_set_channels(const RID &p_instance, const Dictionary &p_channels) override;
            void glare_set_material(const Ref<Material> &p_material) override;
            void instance_set_part_visible(const RID &p_instance, const String &p_part, bool p_visible) override;
            void instance_set_part_material_override(
                    const RID &p_instance, const String &p_part, const Ref<Material> &p_material) override;
            void
            instance_set_part_emission_energy(const RID &p_instance, const String &p_part, float p_energy) override;
            void instance_set_emission_energy(const RID &p_instance, float p_energy) override;
            void instance_set_layer_mask(const RID &p_instance, uint32_t p_mask) override;
            void instance_set_space(const RID &p_instance, const RID &p_space) override;
            bool instance_has_light(const RID &p_instance, const String &p_light) const override;
            void instance_set_lights_state(const RID &p_instance, const Dictionary &p_lights_state) override;
            void instance_set_lights_dimmed(
                    const RID &p_instance, const Dictionary &p_lights_dimmed, float p_multiplier) override;
            void instance_set_lights_colors(const RID &p_instance, const Dictionary &p_lights_colors) override;
            void instance_attach_signal_head(const RID &p_instance, const RID &p_signal_head) override;
            RID signal_head_get_instance(const RID &p_signal_head) const override;
            void instance_set_material_overlay(const RID &p_instance, const Ref<Material> &p_material) override;
            Ref<Material> instance_get_material_overlay(const RID &p_instance) const override;
            void instance_set_shader_parameter(
                    const RID &p_instance, const StringName &p_name, const Variant &p_value) override;
            void instance_set_repeat_count(const RID &p_instance, int64_t p_count) override;
            TypedArray<Material> instance_get_materials(const RID &p_instance) const override;
            Dictionary instance_get_repeat(const RID &p_instance) const override;
            void instance_set_material_overrides(const RID &p_instance, const Dictionary &p_overrides) override;
            ModelRenderingServer::ClockRate instance_get_clock_rate(const RID &p_instance) const override;
            void instance_set_world_channels(const RID &p_instance, const Dictionary &p_channels) override;
            void instance_set_skins(const RID &p_instance, const PackedStringArray &p_skins) override;
            void instance_set_replaceable_textures(const RID &p_instance, const Dictionary &p_textures) override;
            void instance_set_painting(const RID &p_instance, const StringName &p_painting) override;
            void instance_set_painting_materials(const RID &p_instance, const Dictionary &p_materials) override;
            Dictionary instance_intersect_segment(
                    const RID &p_instance, const Vector3 &p_from, const Vector3 &p_to) const override;
            Dictionary instance_part_intersect_segment(
                    const RID &p_instance, const StringName &p_part, const Vector3 &p_from,
                    const Vector3 &p_to) const override;
            void instance_set_part_material_overlay(
                    const RID &p_instance, const StringName &p_part, const Ref<Material> &p_material) override;
            TypedArray<Dictionary> instance_get_part_controls(const RID &p_instance) const override;
            void instance_set_part_levels(const RID &p_instance, const Dictionary &p_levels) override;
            Dictionary instance_get_interactive_parts(const RID &p_instance) const override;
            Dictionary instance_get_own_channels(const RID &p_instance) const override;
            void instance_set_part_rotation_control(
                    const RID &p_instance, const StringName &p_part, const Dictionary &p_control) override;
            TypedArray<Dictionary> light_get_list() const override;
    };
} // namespace godot
