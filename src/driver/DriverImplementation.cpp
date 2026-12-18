#include "DriverImplementation.hpp"
#include <godot_cpp/core/math.hpp>

namespace godot {
    void DriverImplementation::_bind_methods() {
        GDVIRTUAL_BIND(_driver_attached, "driver");
        GDVIRTUAL_BIND(_driver_detached, "driver");
        GDVIRTUAL_BIND(_handle_command, "driver", "command");
        GDVIRTUAL_BIND(_update, "driver");
        GDVIRTUAL_BIND(_control_taken, "driver");
        GDVIRTUAL_BIND(_get_seconds_until_departure, "driver", "hours");
        GDVIRTUAL_BIND(_get_state, "driver");
    }

    void DriverImplementation::driver_attached(const RID &p_driver) {
        GDVIRTUAL_CALL(_driver_attached, p_driver);
    }

    void DriverImplementation::driver_detached(const RID &p_driver) {
        GDVIRTUAL_CALL(_driver_detached, p_driver);
    }

    void DriverImplementation::handle_command(const RID &p_driver, const Ref<DriverCommand> &p_command) {
        GDVIRTUAL_CALL(_handle_command, p_driver, p_command);
    }

    void DriverImplementation::update(const RID &p_driver) {
        GDVIRTUAL_CALL(_update, p_driver);
    }

    void DriverImplementation::control_taken(const RID &p_driver) {
        GDVIRTUAL_CALL(_control_taken, p_driver);
    }

    double DriverImplementation::get_seconds_until_departure(const RID &p_driver, const double p_hours) const {
        double seconds = Math::NaN;
        GDVIRTUAL_CALL(_get_seconds_until_departure, p_driver, p_hours, seconds);
        return seconds;
    }

    Ref<DriverState> DriverImplementation::get_state(const RID &p_driver) const {
        Ref<DriverState> state;
        GDVIRTUAL_CALL(_get_state, p_driver, state);
        return state;
    }
} // namespace godot
