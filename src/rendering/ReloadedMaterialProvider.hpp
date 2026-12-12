#pragma once
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/gdvirtual.gen.inc>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector2i.hpp>

namespace godot {
    /* A source of the materials the world names (ReloadedMaterialServer.provider_register()): the materials of
     * the scheme it is registered as, each by its path - the rest of its name, <scheme>://<path>. It delivers
     * materials that exist - one instance a name, as long as it lives - and makes none per request. A plugin's
     * provider derives from this one (_material_get() and the rest in a script) and is made, held and registered
     * by whoever has its materials: the plugin's ReloadedRuntimePlugin, or what mounts a pack of them - the server
     * is handed its ObjectID and holds it until it unregisters. Asked on any thread: a call outlives an
     * unregistration meanwhile. */
    class ReloadedMaterialProvider : public RefCounted {
            GDCLASS(ReloadedMaterialProvider, RefCounted)

        private:
            bool weathered = false;

        protected:
            static void _bind_methods();

            GDVIRTUAL2RC(Ref<Material>, _material_get, String, Dictionary)
            GDVIRTUAL1RC(Vector2i, _material_get_texture_size, String)
            GDVIRTUAL1RC(double, _material_get_texture_length, String)

        public:
            /* Its materials lay the environment's weather over themselves: no snow is laid over them
             * (WorldMeshPlacement) */
            void set_weathered(bool p_weathered);
            bool get_weathered() const;

            /* The material of p_path, null for none; p_options: ReloadedMaterialServer's OPTION_* */
            Ref<Material> material_get(const String &p_path, const Dictionary &p_options) const;
            /* The size of the material's texture in texels, zero when unknown */
            Vector2i material_get_texture_size(const String &p_path) const;
            /* The length the material's texture covers along a track [m], -1 when it declares none */
            double material_get_texture_length(const String &p_path) const;
    };
} // namespace godot
