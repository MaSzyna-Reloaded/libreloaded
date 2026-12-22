#include "plugins/RuntimePlugin.hpp"
#include <godot_cpp/core/class_db.hpp>

namespace godot {
    void RuntimePlugin::_bind_methods() {
        GDVIRTUAL_BIND(_plugin_enable);
        GDVIRTUAL_BIND(_plugin_disable);
    }

    void RuntimePlugin::_notification(const int p_what) {
        if (p_what == NOTIFICATION_ENTER_TREE) {
            GDVIRTUAL_CALL(_plugin_enable);
        } else if (p_what == NOTIFICATION_EXIT_TREE) {
            GDVIRTUAL_CALL(_plugin_disable);
        }
    }
} // namespace godot
