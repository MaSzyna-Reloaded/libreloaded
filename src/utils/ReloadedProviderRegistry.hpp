#pragma once

#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/core/object_id.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/mutex.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace godot {
    /* The providers of one kind of resource, held by the manager of that kind (ReloadedMaterialServer's materials,
     * ModelRenderingServer's backends), each by the name it is registered as and its ObjectID: a resource named
     * <scheme>://<path> (ReloadedUri) is its scheme's provider's, by the path (provider_resolve()). A name is one
     * provider's until it unregisters - another is refused it, and cannot let it go. Registered, unregistered and
     * read on any thread: every operation holds the registry's lock. */
    class ReloadedProviderRegistry {
        private:
            /* A registered provider: its ObjectID, and itself while it is registered when it is a RefCounted - what
             * provider_resolve() hands out on another thread then outlives its unregistration */
            struct Provider {
                    ObjectID id;
                    Ref<RefCounted> held;
            };

            /* What the providers provide, for the messages */
            String kind;
            HashMap<StringName, Provider> providers;
            mutable Mutex mutex;

        public:
            explicit ReloadedProviderRegistry(const String &p_kind);

            /* p_provider_id provides the resources of the scheme p_name from now on; false - an error - when the
             * name is another provider's */
            bool provider_register(const StringName &p_name, uint64_t p_provider_id);
            /* p_provider_id lets the scheme p_name go; false when it is no provider's, and - an error - when it is
             * another provider's: only the one registered as a name lets it go */
            bool provider_unregister(const StringName &p_name, uint64_t p_provider_id);
            /* The provider registered as p_name, by its ObjectID; 0 for none */
            uint64_t provider_get(const StringName &p_name) const;
            PackedStringArray provider_get_list() const;
            /* The provider registered as p_name; null for none */
            Object *provider_get_object(const StringName &p_name) const;
            /* The provider of p_uri's scheme, and p_uri's path in p_path; null - warned, naming the URI - when the
             * URI has no scheme or no provider is registered as it. A RefCounted provider is held by what it returns:
             * kept for the call, it outlives an unregistration on another thread meanwhile */
            Variant provider_resolve(const String &p_uri, String &p_path) const;
    };
} // namespace godot
