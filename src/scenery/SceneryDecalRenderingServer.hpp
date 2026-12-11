#pragma once

#include "scenery/DecalData.hpp"
#include "utils/RIDHash.hpp"
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/string_name.hpp>

namespace godot {
    /// Decals - stamps put on the surfaces of a world's meshes - drawn by a RenderingServer decal
    /// only while the camera is within their range (SceneryStreamingServer). A decal projects onto the
    /// instances on RECEIVER_LAYER alone (the meshes that take decals,
    /// SceneryMeshRenderingServer.mesh_set_layer_mask()), so nothing else of the world is decorated. A stamp's picture
    /// is pinned here by its id (stamp_set()): it stays in the renderer's decal atlas while it is pinned. A decal in
    /// view whose stamp is not pinned yet waits for it.
    class SceneryDecalRenderingServer : public Object {
            GDCLASS(SceneryDecalRenderingServer, Object)

        public:
            /// The layer of the instances that take decals; a decal is cast onto this layer alone
            static constexpr uint32_t RECEIVER_LAYER = 1 << 20;
            /// The length of a decal's distance fade, in front of its range's end [m]
            static constexpr float DISTANCE_FADE_LENGTH = 30.0f;
            /// The signals' names (decal_built(decal), decal_cleared(decal))
            static const char *decal_built_signal;
            static const char *decal_cleared_signal;

        protected:
            static void _bind_methods();

        private:
            struct DecalPlacement {
                    Ref<DecalData> data;
                    RID scenario;
                    /// SceneryStreamingServer's registration
                    RID stream_rid;
                    /// The RenderingServer decal and its instance while it is built, invalid otherwise
                    RID base;
                    RID instance;
                    /// In view, its stamp not pinned yet: built by stamp_set()
                    bool waiting = false;
            };
            RIDMap<DecalPlacement> placements;
            HashMap<StringName, Ref<Texture2D>> stamps;
            int stream_owner = 0;

            void _build(const RID &p_decal, DecalPlacement &p_placement);
            void _clear(const RID &p_decal, DecalPlacement &p_placement);
            void _stream_build(const RID &p_decal, const Variant &p_preloaded);
            void _stream_clear(const RID &p_decal);

        public:
            SceneryDecalRenderingServer();
            ~SceneryDecalRenderingServer() override;

            static SceneryDecalRenderingServer *get_instance() {
                return singleton;
            }

        private:
            /// The one instance, as the engine's servers keep theirs: set by the constructor, cleared by the destructor
            static inline SceneryDecalRenderingServer *singleton = nullptr;

        public:
            /* `p_data` put in `p_scenario`, drawn while the camera is within its range_max */
            RID decal_create(const Ref<DecalData> &p_data, const RID &p_scenario);
            /* Its data changed: the decal is drawn again from the new data, while it is in view */
            void decal_set_data(const RID &p_decal, const Ref<DecalData> &p_data);
            /* The world it is drawn in; an empty RID draws it nowhere */
            void decal_set_scenario(const RID &p_decal, const RID &p_scenario);
            void decal_free(const RID &p_decal);
            /* The picture of the stamp `p_stamp`, pinned until stamp_free(); the decals of it in view are drawn with it
             */
            void stamp_set(const StringName &p_stamp, const Ref<Texture2D> &p_texture);
            /* Unpins the stamp's picture: its decals in view are no longer drawn, until it is set again */
            void stamp_free(const StringName &p_stamp);
    };
} // namespace godot
