#pragma once

#include "macros.hpp"
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/vector3.hpp>

namespace godot {
    /* One decal in the game - a stamp (a picture, graffiti) put on the surfaces of a world's meshes:
     * which stamp (its picture pinned by SceneryDecalRenderingServer.stamp_set()), where its box stands,
     * how big it is and how far it is seen; drawn through SceneryDecalRenderingServer. A world layer
     * holds them (WorldLayer.decals). Its name is the resource's own. */
    class DecalData : public Resource {
            GDCLASS(DecalData, Resource)

        private:
            /* The stamp's id - the picture SceneryDecalRenderingServer.stamp_set() pinned under it */
            StringName stamp;
            /* Its centre, in the world's frame [m] */
            Vector3 position;
            /* Euler angles (radians), same order as Node3D.rotation */
            Vector3 rotation;
            /* Its box [m]: x and z across the surface, y its depth (as Godot's Decal.size) */
            Vector3 size = Vector3(1.0, 1.0, 1.0);
            /* The tint; its alpha is the opacity */
            Color modulate = Color(1.0, 1.0, 1.0, 1.0);
            /* How much the stamp's colour replaces the surface's own: 1 - all of it, 0 - none */
            float albedo_mix = 1.0;
            /* How much the decal fades where the surface turns away from it: 0 - not at all, 1 - fully */
            float normal_fade = 0.0;
            /* How far the decal fades out above and below its box [m] */
            float upper_fade = 0.3;
            float lower_fade = 0.3;
            /* Drawn up to this distance from the camera [m]; the decal fades out before it */
            double range_max = 150.0;

        protected:
            static void _bind_methods();

        public:
            MAKE_GS(StringName, stamp);
            MAKE_GS(Vector3, position);
            MAKE_GS(Vector3, rotation);
            MAKE_GS(Vector3, size);
            MAKE_GS(Color, modulate);
            MAKE_GS_NR(float, albedo_mix);
            MAKE_GS_NR(float, normal_fade);
            MAKE_GS_NR(float, upper_fade);
            MAKE_GS_NR(float, lower_fade);
            MAKE_GS_NR(double, range_max);

            /// A copy of the decal placed p_offset further
            Ref<DecalData> translated(const Vector3 &p_offset) const;
    };
} // namespace godot
