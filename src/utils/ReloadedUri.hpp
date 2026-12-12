#pragma once

#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/string.hpp>

namespace godot {
    /* The name of a resource the data gives it, <scheme>://<path>, taken apart: its scheme names whoever provides
     * it - a provider registered with the manager of its kind (ReloadedProviderRegistry), the kind known from where
     * the name stands - and its path is that provider's own name of it. A name of an empty scheme, or with no
     * separator, is no URI. */
    class ReloadedUri : public Object {
            GDCLASS(ReloadedUri, Object)

        public:
            /* Between a name's scheme and its path */
            static constexpr const char *SEPARATOR = "://";

        protected:
            static void _bind_methods();

        public:
            /* The scheme of p_uri; "" when it is no URI */
            static String scheme(const String &p_uri);
            /* What follows the scheme of p_uri; "" when it is no URI */
            static String path(const String &p_uri);
    };
} // namespace godot
