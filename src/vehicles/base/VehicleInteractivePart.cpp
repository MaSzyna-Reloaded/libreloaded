#include "VehicleInteractivePart.hpp"
#include "macros.hpp"

namespace godot {
    void VehicleInteractivePart::_bind_methods() {
        BIND_PROPERTY(VehicleInteractivePart, Variant::STRING_NAME, part_name);
        BIND_PROPERTY(VehicleInteractivePart, Variant::STRING, caption);
        BIND_PROPERTY(VehicleInteractivePart, Variant::INT, states);
        BIND_PROPERTY(VehicleInteractivePart, Variant::FLOAT, operating_time);
        BIND_PROPERTY(VehicleInteractivePart, Variant::VECTOR3, axis);
        BIND_PROPERTY(VehicleInteractivePart, Variant::FLOAT, opening_angle);
        BIND_PROPERTY(VehicleInteractivePart, Variant::VECTOR2, limits);
    }

    void VehicleInteractivePart::set_part_name(const StringName &p_value) {
        part_name = p_value;
        emit_changed();
    }

    StringName VehicleInteractivePart::get_part_name() const {
        return part_name;
    }

    void VehicleInteractivePart::set_caption(const String &p_value) {
        caption = p_value;
        emit_changed();
    }

    String VehicleInteractivePart::get_caption() const {
        return caption;
    }

    void VehicleInteractivePart::set_states(const int p_value) {
        states = p_value;
        emit_changed();
    }

    int VehicleInteractivePart::get_states() const {
        return states;
    }

    void VehicleInteractivePart::set_operating_time(const double p_value) {
        operating_time = p_value;
        emit_changed();
    }

    double VehicleInteractivePart::get_operating_time() const {
        return operating_time;
    }

    void VehicleInteractivePart::set_axis(const Vector3 &p_value) {
        axis = p_value;
        emit_changed();
    }

    Vector3 VehicleInteractivePart::get_axis() const {
        return axis;
    }

    void VehicleInteractivePart::set_opening_angle(const double p_value) {
        opening_angle = p_value;
        emit_changed();
    }

    double VehicleInteractivePart::get_opening_angle() const {
        return opening_angle;
    }

    void VehicleInteractivePart::set_limits(const Vector2 &p_value) {
        limits = p_value;
        emit_changed();
    }

    Vector2 VehicleInteractivePart::get_limits() const {
        return limits;
    }
} // namespace godot
