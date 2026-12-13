#pragma once
#include "rendering/ModelRenderingServer.hpp"
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/aabb.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace godot {
    /* What ModelRenderingServer forwards the drawing of a model to: the renderer of one kind of models,
     * registered by its name (ModelRenderingServer::backend_register()). It loads a model of its own by
     * its file, and places, poses, lights and picks its instances by RID. Every instance it makes is
     * announced by instance_created - also one it makes for itself, outside the server - so that the
     * server forwards the instance's calls to it. */
    class ModelRenderingBackend : public Object {
            GDCLASS(ModelRenderingBackend, Object)

        public:
            static constexpr const char *REPEAT_COUNT = "count";
            static constexpr const char *REPEAT_FIT = "fit";
            static constexpr const char *REPEAT_MATERIALS = "materials";
            static constexpr const char *REPEAT_STEP = "step";

            using Instancer = ModelRenderingServer::Instancer;
            using InstanceKind = ModelRenderingServer::InstanceKind;

            static const char *instance_created_signal;
            static const char *instance_built_signal;
            /// A built instance has been cleared and stays, with nothing built of it (a placement the
            /// camera has left), until it is built again
            static const char *instance_cleared_signal;
            static const char *instance_freed_signal;

        protected:
            static void _bind_methods();

        public:
            /// The model of the name, shared by every instance of it while it lives; the backend finds
            /// its file
            virtual Ref<Resource> model_load(const String &p_name) = 0;
            /// The files of the model's materials read ahead, on the calling thread; what it returns
            /// holds them until the build has made the materials
            virtual Variant material_preload(
                    const Ref<Resource> &p_model, const String &p_data_path, const PackedStringArray &p_skins,
                    int p_max_texture_size) = 0;

            /// An empty instance of the model; instance_created as it is made
            virtual RID
            instance_create(const Ref<Resource> &p_model, Instancer p_instancer, InstanceKind p_instance_kind) = 0;
            /// A placement of the model of the name, built only while the camera is within p_range_end of
            /// it (SceneryStreamingServer) and cleared when it leaves; instance_created as it is made
            virtual RID instance_register(
                    const String &p_name, const PackedStringArray &p_skins, const Transform3D &p_transform,
                    float p_range_begin, float p_range_end, const RID &p_scenario) = 0;
            /// instance_freed as it goes
            virtual void instance_free(const RID &p_instance) = 0;
            /// Builds (or builds again) what the instance draws; instance_built when done
            virtual void instance_build(const RID &p_instance) = 0;
            virtual void instance_set_options(
                    const RID &p_instance, const String &p_data_path, const PackedStringArray &p_skins,
                    const Array &p_exclude_node_names, bool p_force_alpha,
                    const TypedArray<NodePath> &p_force_alpha_part_paths, int p_max_texture_size,
                    bool p_low_poly_interior) = 0;
            virtual void instance_set_scenario(const RID &p_instance, const RID &p_scenario) = 0;
            virtual void instance_set_transform(const RID &p_instance, const Transform3D &p_transform) = 0;
            virtual void instance_set_visible(const RID &p_instance, bool p_visible) = 0;
            /// The node a node tree is built under (INSTANCER_NODES), by its ObjectID
            virtual void instance_attach_object_instance_id(const RID &p_instance, uint64_t p_id) = 0;
            /// Where the model sits in the attached node
            virtual void instance_set_node_transform(const RID &p_instance, const Transform3D &p_transform) = 0;
            /// Builds the instance again with another instancer, keeping the RID and everything set on it
            virtual void instance_set_instancer(const RID &p_instance, Instancer p_instancer) = 0;
            /// The bounds of every mesh of the model, in the model's space
            virtual AABB instance_get_aabb(const RID &p_instance) const = 0;
            /// Where the instance stands in its scenario
            virtual Transform3D instance_get_transform(const RID &p_instance) const = 0;

            virtual bool instance_has_part(const RID &p_instance, const String &p_part) const = 0;
            /// The part's transform in the model, without any pose
            virtual Transform3D instance_get_part_transform(const RID &p_instance, const String &p_part) const = 0;
            /// Poses parts, by name, on top of their own transform: {part: Transform3D}, kept across
            /// rebuilds; an empty transform takes a part back to rest
            virtual void instance_set_part_poses(const RID &p_instance, const Dictionary &p_poses) = 0;
            /// The values of the channels the model's parts are driven by: {channel: value}, kept
            /// across rebuilds; a backend of no driven parts does nothing
            virtual void instance_set_channels(const RID &p_instance, const Dictionary &p_channels);
            /// What a model's lit lamp's glare is drawn with, for the instances built from now on; a
            /// backend of no lamps of its models' own does nothing
            virtual void glare_set_material(const Ref<Material> &p_material);
            virtual void instance_set_part_visible(const RID &p_instance, const String &p_part, bool p_visible) = 0;
            /// Draws the part with p_material instead of its own
            virtual void instance_set_part_material_override(
                    const RID &p_instance, const String &p_part, const Ref<Material> &p_material) = 0;
            /// The self-illumination of the part and of everything under it; below 0 the instance's own
            virtual void
            instance_set_part_emission_energy(const RID &p_instance, const String &p_part, float p_energy) = 0;
            /// The self-illumination of every emissive material of the instance
            virtual void instance_set_emission_energy(const RID &p_instance, float p_energy) = 0;
            /// The render layers the instance is drawn on (VisualInstance3D.layers); a backend of no
            /// layers does nothing
            virtual void instance_set_layer_mask(const RID &p_instance, uint32_t p_mask);
            /// The physics space the collision shapes of the model are in; a backend of no shapes does
            /// nothing
            virtual void instance_set_space(const RID &p_instance, const RID &p_space);
            /// How much smoke the emitters the model carries give, 0 none to 1 full; a backend of no
            /// emitters does nothing
            virtual void instance_set_smoke_intensity(const RID &p_instance, float p_intensity);
            /// The textures that replace the textures of the materials of a slot
            /// (ModelRenderingServer.instance_set_replaceable_textures()); a backend of no such slots
            /// does nothing
            virtual void instance_set_replaceable_textures(const RID &p_instance, const Dictionary &p_textures);
            /// The model's painting the instance is drawn in (ModelRenderingServer.instance_set_painting())
            virtual void instance_set_painting(const RID &p_instance, const StringName &p_painting);
            /// A painting of the materials given (ModelRenderingServer.instance_set_painting_materials())
            virtual void instance_set_painting_materials(const RID &p_instance, const Dictionary &p_materials);
            /// How many times the model's part repeated is drawn in all
            /// (ModelRenderingServer.instance_set_repeat_count()); a backend of no such parts does nothing
            virtual void instance_set_repeat_count(const RID &p_instance, int64_t p_count);
            /// The materials of the instance's model, each once; none of a backend that cannot tell
            virtual TypedArray<Material> instance_get_materials(const RID &p_instance) const;
            /// The instance's repeated part: the count it draws now (REPEAT_COUNT), whether its count
            /// follows the text of its display (REPEAT_FIT, the model's repeat_fit), the step its copies
            /// go by in the model's frame (REPEAT_STEP, none of a model of no repeated part), and the
            /// part's materials, each with that step in the frame of its mesh
            /// (REPEAT_MATERIALS, {material: step}); each copy
            /// is drawn with its number (INSTANCE_CUSTOM.r, the part's own 0). Empty of a backend of
            /// no such parts
            virtual Dictionary instance_get_repeat(const RID &p_instance) const;
            /// The materials the instance draws in place of its model's own: {model's: drawn with}; a
            /// backend that cannot does nothing
            virtual void instance_set_material_overrides(const RID &p_instance, const Dictionary &p_overrides);
            /// How often the instance's model reads the world's clock (ModelRenderingServer.ClockRate):
            /// none, a channel of the minute or the hour, the second, or a clip looping by the
            /// simulation's time; a backend of no such channels reads none
            virtual ModelRenderingServer::ClockRate instance_get_clock_rate(const RID &p_instance) const;
            /// The channels of the world (clock.*) the instance reads where its own give none
            /// (ModelRenderingServer); a backend of no such channels does nothing
            virtual void instance_set_world_channels(const RID &p_instance, const Dictionary &p_channels);

            /// The model has the light, by name
            virtual bool instance_has_light(const RID &p_instance, const String &p_light) const = 0;
            /// The model's lights on or off, by name: {light: bool}
            virtual void instance_set_lights_state(const RID &p_instance, const Dictionary &p_lights_state) = 0;
            /// The model's lights dimmed, by name: {light: bool}, by p_multiplier
            virtual void instance_set_lights_dimmed(
                    const RID &p_instance, const Dictionary &p_lights_dimmed, float p_multiplier) = 0;
            /// The model's lights' colours, by name: {light: Color}, over the colour each light carries
            virtual void instance_set_lights_colors(const RID &p_instance, const Dictionary &p_lights_colors) = 0;
            /// The instance draws the SignallingServer signal head's lights, and frees it with them
            virtual void instance_attach_signal_head(const RID &p_instance, const RID &p_signal_head) = 0;
            /// The instance of this backend's the signal head is attached to; RID() for none
            virtual RID signal_head_get_instance(const RID &p_signal_head) const = 0;

            /// Drawn over the instance's own materials (an outline), none for nothing
            virtual void instance_set_material_overlay(const RID &p_instance, const Ref<Material> &p_material) = 0;
            /// What is drawn over the instance's own materials, none for nothing
            virtual Ref<Material> instance_get_material_overlay(const RID &p_instance) const = 0;
            /// A per-instance uniform of the instance's shaders ("instance uniform"), on all its meshes -
            /// kept across a rebuild; null takes it off
            virtual void
            instance_set_shader_parameter(const RID &p_instance, const StringName &p_name, const Variant &p_value) = 0;
            /// The instance's replaceable materials take the skins - in what is built, as it stands,
            /// with nothing built again
            virtual void instance_set_skins(const RID &p_instance, const PackedStringArray &p_skins) = 0;
            /// The nearest hit of the segment on the instance's meshes: {position, distance}, empty for none
            virtual Dictionary
            instance_intersect_segment(const RID &p_instance, const Vector3 &p_from, const Vector3 &p_to) const = 0;
            /// The nearest hit of the segment on the meshes of the instance's part and its children, as
            /// instance_intersect_segment() gives it; a backend of no such parts meets none
            virtual Dictionary instance_part_intersect_segment(
                    const RID &p_instance, const StringName &p_part, const Vector3 &p_from, const Vector3 &p_to) const;
            /// Drawn over the materials of the instance's part and its children (an outline), none for
            /// nothing; a backend of no such parts draws none
            virtual void instance_set_part_material_overlay(
                    const RID &p_instance, const StringName &p_part, const Ref<Material> &p_material);
            /// The part turned by a channel as p_control says (the model format's rotation_control), in
            /// place of what its model says; a backend of no such parts turns none
            virtual void instance_set_part_rotation_control(
                    const RID &p_instance, const StringName &p_part, const Dictionary &p_control);
            /// The parts its model's data turns or shifts by a channel (the model format's
            /// rotation_control and translation_control), each {part, source, time, default}: what
            /// ModelRenderingServer moves to its channel's value over its time [s]; none of a backend
            /// of no such parts
            virtual TypedArray<Dictionary> instance_get_part_controls(const RID &p_instance) const;
            /// Where each part moved by a channel stands now, {part: level}, in place of its channel's
            /// value - ModelRenderingServer's, on its way to it; a backend of no such parts does nothing
            virtual void instance_set_part_levels(const RID &p_instance, const Dictionary &p_levels);
            /// The parts of its model a player operates, {part: {caption, states, source, operation,
            /// target}} (the model format's interaction); none of a backend of no such parts
            virtual Dictionary instance_get_interactive_parts(const RID &p_instance) const;
            /// The channels the instance tells of itself, the backend their one author, {channel: value}
            /// (a light group's light.<light_id>); none of a backend of no such channels
            virtual Dictionary instance_get_own_channels(const RID &p_instance) const;
            /// The lights it has made in the RenderingServer for its instances, a Dictionary each of
            /// ModelRenderingServer's LIGHT_* keys but LIGHT_BACKEND; none of a backend of no such lights
            virtual TypedArray<Dictionary> light_get_list() const;
    };
} // namespace godot
