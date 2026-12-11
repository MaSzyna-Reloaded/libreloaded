#pragma once

#include "macros.hpp"
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/dictionary.hpp>

namespace godot {
    /* The pictures of a world's stamps (decals.res): {stamp id: Texture2D}, each stored lossless. A world
     * loads them with its content and pins each by its id (SceneryDecalRenderingServer.stamp_set()). Saved
     * by its class name, it names no script. */
    class DecalStamps : public Resource {
            GDCLASS(DecalStamps, Resource)

        private:
            /* The stamp's id (StringName) -> its picture (Texture2D) */
            Dictionary stamps;

        protected:
            static void _bind_methods();

        public:
            MAKE_GS(Dictionary, stamps);
    };
} // namespace godot
