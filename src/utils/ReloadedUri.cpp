#include "ReloadedUri.hpp"

namespace godot {
    void ReloadedUri::_bind_methods() {
        ClassDB::bind_static_method(get_class_static(), D_METHOD("scheme", "uri"), &ReloadedUri::scheme);
        ClassDB::bind_static_method(get_class_static(), D_METHOD("path", "uri"), &ReloadedUri::path);
    }

    String ReloadedUri::scheme(const String &p_uri) {
        const int64_t separator = p_uri.find(SEPARATOR);
        return separator > 0 ? p_uri.substr(0, separator) : String();
    }

    String ReloadedUri::path(const String &p_uri) {
        const int64_t separator = p_uri.find(SEPARATOR);
        return separator > 0 ? p_uri.substr(separator + String(SEPARATOR).length()) : String();
    }
} // namespace godot
