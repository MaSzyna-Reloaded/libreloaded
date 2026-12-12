#pragma once
#include "rendering/ReloadedMaterialProvider.hpp"
#include "utils/ReloadedProviderRegistry.hpp"

#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/vector2i.hpp>

namespace godot {
    /* The materials the world names - a track's rails and bed, a mesh's surfaces - by the name the data gives
     * them: a URI, <scheme>://<path> (ReloadedUri), the scheme the name a provider is registered as
     * (provider_register(): a ReloadedMaterialProvider, by its ObjectID), the path its own name of the
     * material. The core knows no material data and has no provider of its own: each plugin, and whatever
     * mounts a pack of materials, registers its own. A name of no scheme, or of one no provider is registered
     * as, has no material: whatever asks draws with its own default, and it is warned of. */
    class ReloadedMaterialServer : public Object {
            GDCLASS(ReloadedMaterialServer, Object)

        public:
            /* The options of material_get(), the keys of its Dictionary */
            enum Option {
                /* The material draws both faces (bool) */
                OPTION_CULL_DISABLED,
            };

        private:
            static ReloadedMaterialServer *singleton;
            /* The registered providers, each held until it unregisters */
            ReloadedProviderRegistry providers{"material"};

            /* The provider of p_uri's scheme and the URI's path (p_path); null - warned - for none. Held for the
             * call: a provider unregistered on another thread meanwhile goes after it */
            Ref<ReloadedMaterialProvider> _get_provider(const String &p_uri, String &p_path) const;

        protected:
            static void _bind_methods();

        public:
            static ReloadedMaterialServer *get_instance();

            ReloadedMaterialServer();
            ~ReloadedMaterialServer() override;

            /* A ReloadedMaterialProvider, by its ObjectID, supplies the materials of the scheme p_name from now
             * on; refused - an error - while another is registered as p_name */
            void provider_register(const StringName &p_name, uint64_t p_provider_id);
            /* The provider p_provider_id lets the scheme p_name go; refused - an error - when another is registered
             * as p_name */
            void provider_unregister(const StringName &p_name, uint64_t p_provider_id);
            /* The provider registered as p_name, by its ObjectID; 0 for none */
            uint64_t provider_get(const StringName &p_name) const;
            PackedStringArray provider_get_list() const;

            /* The material of the name, null when there is none or no provider of its scheme */
            Ref<Material> material_get(const String &p_uri, const Dictionary &p_options = Dictionary()) const;
            /* The material of the name lays the environment's weather over itself (its provider's weathered) */
            bool material_get_weathered(const String &p_uri) const;
            /* The size of the material's texture in texels, zero when unknown */
            Vector2i material_get_texture_size(const String &p_uri) const;
            /* The length the material's texture covers along a track [m], -1 when the material declares
             * none */
            double material_get_texture_length(const String &p_uri) const;
    };
} // namespace godot

VARIANT_ENUM_CAST(ReloadedMaterialServer::Option)
