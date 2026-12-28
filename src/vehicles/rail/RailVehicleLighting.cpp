#include "RailVehicleLighting.hpp"
#include <godot_cpp/variant/utility_functions.hpp>

namespace godot {
    void RailVehicleLighting::_bind_methods() {
        BIND_ENUM_CONSTANT(LIGHT_END_FRONT);
        BIND_ENUM_CONSTANT(LIGHT_END_REAR);
        BIND_ENUM_CONSTANT(LIGHT_TYPE_HEADLIGHT_UPPER);
        BIND_ENUM_CONSTANT(LIGHT_TYPE_HEADLIGHT_LEFT);
        BIND_ENUM_CONSTANT(LIGHT_TYPE_HEADLIGHT_RIGHT);
        BIND_ENUM_CONSTANT(LIGHT_TYPE_REDMARKER_LEFT);
        BIND_ENUM_CONSTANT(LIGHT_TYPE_REDMARKER_RIGHT);
        BIND_ENUM_CONSTANT(LIGHT_TYPE_HIGH_BEAM_LEFT);
        BIND_ENUM_CONSTANT(LIGHT_TYPE_HIGH_BEAM_RIGHT);
        BIND_PROPERTY(RailVehicleLighting, Variant::COLOR, head_light_color, "head_light");
        BIND_PROPERTY(RailVehicleLighting, Variant::FLOAT, head_light_dimmed_multiplier, "head_light");
        BIND_PROPERTY(RailVehicleLighting, Variant::FLOAT, head_light_normal_multiplier, "head_light");
        BIND_PROPERTY(
                RailVehicleLighting, Variant::FLOAT, head_light_high_beam_dimmed_multiplier, "head_light/high_beam");
        BIND_PROPERTY(
                RailVehicleLighting, Variant::FLOAT, head_light_high_beam_normal_multiplier, "head_light/high_beam");
        BIND_PROPERTY(RailVehicleLighting, Variant::INT, lights_default_selector_position, "lights");
        BIND_PROPERTY(RailVehicleLighting, Variant::BOOL, lights_wrap_selector, "lights");
        BIND_PROPERTY_W_HINT_RES_ARRAY(
                RailVehicleLighting, Variant::ARRAY, lights_list, "lights", PROPERTY_HINT_TYPE_STRING,
                "RailVehicleLightListItem");
        BIND_PROPERTY(RailVehicleLighting, Variant::INT, instrument_type);
        BIND_PROPERTY(RailVehicleLighting, Variant::BOOL, dimmer_list_cycle, "dimmer");
        BIND_PROPERTY(RailVehicleLighting, Variant::INT, dimmer_list_default_position, "dimmer");
        BIND_PROPERTY_W_HINT_RES_ARRAY(
                RailVehicleLighting, Variant::ARRAY, dimmer_list_positions, "dimmer", PROPERTY_HINT_TYPE_STRING,
                "RailVehicleDimmerListItem");
        BIND_PROPERTY(RailVehicleLighting, Variant::BOOL, front_redmarkers_fitted, "redmarkers");
        BIND_PROPERTY(RailVehicleLighting, Variant::BOOL, rear_redmarkers_fitted, "redmarkers");
        ClassDB::bind_method(
                D_METHOD("increase_light_selector_position"), &RailVehicleLighting::increase_light_selector_position);
        ClassDB::bind_method(
                D_METHOD("decrease_light_selector_position"), &RailVehicleLighting::decrease_light_selector_position);
        ClassDB::bind_method(D_METHOD("light", "light", "enabled"), &RailVehicleLighting::light);
        ClassDB::bind_method(D_METHOD("light_is_enabled", "light"), &RailVehicleLighting::light_is_enabled);
        ClassDB::bind_method(D_METHOD("light_switch", "light", "enabled"), &RailVehicleLighting::light_switch);
        ClassDB::bind_method(D_METHOD("redmarkers_toggle", "end"), &RailVehicleLighting::redmarkers_toggle);
        ClassDB::bind_method(D_METHOD("headlights_dim", "enabled"), &RailVehicleLighting::headlights_dim);
        ClassDB::bind_method(D_METHOD("headlights_dimmer_increase"), &RailVehicleLighting::headlights_dimmer_increase);
        ClassDB::bind_method(D_METHOD("headlights_dimmer_decrease"), &RailVehicleLighting::headlights_dimmer_decrease);
        ClassDB::bind_method(D_METHOD("get_dimmer_position"), &RailVehicleLighting::get_dimmer_position);
        ClassDB::bind_method(D_METHOD("get_dimmer_position_count"), &RailVehicleLighting::get_dimmer_position_count);
        ClassDB::bind_method(D_METHOD("get_headlights_dimmed"), &RailVehicleLighting::get_headlights_dimmed);
        ClassDB::bind_method(D_METHOD("get_headlights_high_beam"), &RailVehicleLighting::get_headlights_high_beam);
        ClassDB::bind_method(D_METHOD("get_headlights_off"), &RailVehicleLighting::get_headlights_off);
        ClassDB::bind_method(D_METHOD("get_any_light_enabled"), &RailVehicleLighting::get_any_light_enabled);
        ADD_SIGNAL(MethodInfo(selector_position_changed_signal, PropertyInfo(Variant::INT, "position")));

        ClassDB::bind_method(D_METHOD("get_position"), &RailVehicleLighting::get_position);
        ClassDB::bind_method(D_METHOD("get_power"), &RailVehicleLighting::get_power);
        ClassDB::bind_method(D_METHOD("get_power_source"), &RailVehicleLighting::get_power_source);
        ClassDB::bind_method(
                D_METHOD("get_front_headlight_upper_enabled"), &RailVehicleLighting::get_front_headlight_upper_enabled);
        ClassDB::bind_method(
                D_METHOD("get_front_headlight_left_enabled"), &RailVehicleLighting::get_front_headlight_left_enabled);
        ClassDB::bind_method(
                D_METHOD("get_front_headlight_right_enabled"), &RailVehicleLighting::get_front_headlight_right_enabled);
        ClassDB::bind_method(
                D_METHOD("get_front_redmarker_left_enabled"), &RailVehicleLighting::get_front_redmarker_left_enabled);
        ClassDB::bind_method(
                D_METHOD("get_front_redmarker_right_enabled"), &RailVehicleLighting::get_front_redmarker_right_enabled);
        ClassDB::bind_method(
                D_METHOD("get_rear_headlight_upper_enabled"), &RailVehicleLighting::get_rear_headlight_upper_enabled);
        ClassDB::bind_method(
                D_METHOD("get_rear_headlight_left_enabled"), &RailVehicleLighting::get_rear_headlight_left_enabled);
        ClassDB::bind_method(
                D_METHOD("get_rear_headlight_right_enabled"), &RailVehicleLighting::get_rear_headlight_right_enabled);
        ClassDB::bind_method(
                D_METHOD("get_rear_redmarker_left_enabled"), &RailVehicleLighting::get_rear_redmarker_left_enabled);
        ClassDB::bind_method(
                D_METHOD("get_rear_redmarker_right_enabled"), &RailVehicleLighting::get_rear_redmarker_right_enabled);
        ClassDB::bind_method(
                D_METHOD("get_active_headlight_upper_enabled"),
                &RailVehicleLighting::get_active_headlight_upper_enabled);
        ClassDB::bind_method(
                D_METHOD("get_active_headlight_left_enabled"), &RailVehicleLighting::get_active_headlight_left_enabled);
        ClassDB::bind_method(
                D_METHOD("get_active_headlight_right_enabled"),
                &RailVehicleLighting::get_active_headlight_right_enabled);
        ClassDB::bind_method(
                D_METHOD("get_active_redmarker_left_enabled"), &RailVehicleLighting::get_active_redmarker_left_enabled);
        ClassDB::bind_method(
                D_METHOD("get_active_redmarker_right_enabled"),
                &RailVehicleLighting::get_active_redmarker_right_enabled);
        ClassDB::bind_method(
                D_METHOD("get_opposite_headlight_upper_enabled"),
                &RailVehicleLighting::get_opposite_headlight_upper_enabled);
        ClassDB::bind_method(
                D_METHOD("get_opposite_headlight_left_enabled"),
                &RailVehicleLighting::get_opposite_headlight_left_enabled);
        ClassDB::bind_method(
                D_METHOD("get_opposite_headlight_right_enabled"),
                &RailVehicleLighting::get_opposite_headlight_right_enabled);
        ClassDB::bind_method(
                D_METHOD("get_opposite_redmarker_left_enabled"),
                &RailVehicleLighting::get_opposite_redmarker_left_enabled);
        ClassDB::bind_method(
                D_METHOD("get_opposite_redmarker_right_enabled"),
                &RailVehicleLighting::get_opposite_redmarker_right_enabled);
    }

    const char *RailVehicleLighting::selector_position_changed_signal = "selector_position_changed";


    void RailVehicleLighting::_register_commands() {
        register_command(
                "increase_light_selector_position",
                callable_mp(this, &RailVehicleLighting::increase_light_selector_position));
        register_command(
                "decrease_light_selector_position",
                callable_mp(this, &RailVehicleLighting::decrease_light_selector_position));
        register_command("light", callable_mp(this, &RailVehicleLighting::light));
        register_command("light_switch", callable_mp(this, &RailVehicleLighting::light_switch));
        register_command("redmarkers_toggle", callable_mp(this, &RailVehicleLighting::redmarkers_toggle));
        register_command("headlights_dim", callable_mp(this, &RailVehicleLighting::headlights_dim));
        register_command(
                "headlights_dimmer_increase", callable_mp(this, &RailVehicleLighting::headlights_dimmer_increase));
        register_command(
                "headlights_dimmer_decrease", callable_mp(this, &RailVehicleLighting::headlights_dimmer_decrease));
        VehicleComponent::_register_commands();
    }

    void RailVehicleLighting::_unregister_commands() {
        unregister_command("increase_light_selector_position");
        unregister_command("decrease_light_selector_position");
        unregister_command("light");
        unregister_command("light_switch");
        unregister_command("redmarkers_toggle");
        unregister_command("headlights_dim");
        unregister_command("headlights_dimmer_increase");
        unregister_command("headlights_dimmer_decrease");
        VehicleComponent::_unregister_commands();
    }

    int RailVehicleLighting::get_dimmer_list_default_position() const {
        return dimmer_list_default_position;
    }

    void RailVehicleLighting::set_dimmer_list_default_position(const int p_position) {
        dimmer_list_default_position = p_position;
        dimmer_position = p_position;
    }

    int RailVehicleLighting::get_dimmer_position() const {
        return dimmer_position;
    }

    int RailVehicleLighting::get_dimmer_position_count() const {
        return dimmer_list_positions.is_empty() ? DEFAULT_DIMMER_POSITION_COUNT
                                                : static_cast<int>(dimmer_list_positions.size());
    }

    void RailVehicleLighting::headlights_dim(const bool p_enabled) {
        dimmer_position = p_enabled ? DEFAULT_DIMMER_DIMMED_POSITION : 0;
    }

    void RailVehicleLighting::headlights_dimmer_increase() {
        if (dimmer_position + 1 < get_dimmer_position_count()) {
            dimmer_position++;
        } else if (dimmer_list_cycle) {
            dimmer_position = 0;
        }
    }

    void RailVehicleLighting::headlights_dimmer_decrease() {
        if (dimmer_position > 0) {
            dimmer_position--;
        } else if (dimmer_list_cycle) {
            dimmer_position = get_dimmer_position_count() - 1;
        }
    }

    Ref<RailVehicleDimmerListItem> RailVehicleLighting::_get_dimmer_item() const {
        Ref<RailVehicleDimmerListItem> item;
        if (dimmer_position < dimmer_list_positions.size()) {
            item = dimmer_list_positions[dimmer_position];
        }
        return item;
    }

    bool RailVehicleLighting::get_headlights_dimmed() const {
        if (dimmer_list_positions.is_empty()) {
            return dimmer_position == DEFAULT_DIMMER_DIMMED_POSITION;
        }
        const Ref<RailVehicleDimmerListItem> item = _get_dimmer_item();
        return item.is_valid() && item->get_dimmed();
    }

    bool RailVehicleLighting::get_headlights_high_beam() const {
        const Ref<RailVehicleDimmerListItem> item = _get_dimmer_item();
        return item.is_valid() && item->get_high_beam();
    }

    bool RailVehicleLighting::get_headlights_off() const {
        const Ref<RailVehicleDimmerListItem> item = _get_dimmer_item();
        return item.is_valid() && item->get_off();
    }
} // namespace godot
