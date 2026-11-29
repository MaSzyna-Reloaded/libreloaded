#include "VehicleInteractiveParts.hpp"
#include "VehicleServer.hpp"

namespace godot {
    namespace {
        /* How close to a position a part's counts as standing at it */
        constexpr double POSITION_EPSILON = 1e-6;
    } // namespace

    const char *VehicleInteractiveParts::toggle_command = "part_toggle";
    const char *VehicleInteractiveParts::set_command = "part_set";

    void VehicleInteractiveParts::_bind_methods() {
        BIND_PROPERTY_W_HINT_RES_ARRAY(
                VehicleInteractiveParts, Variant::ARRAY, parts, PROPERTY_HINT_TYPE_STRING, "VehicleInteractivePart");
        ClassDB::bind_method(D_METHOD("part_toggle", "part"), &VehicleInteractiveParts::part_toggle);
        ClassDB::bind_method(D_METHOD("part_set", "part", "position"), &VehicleInteractiveParts::part_set);
        ClassDB::bind_method(D_METHOD("part_get_position", "part"), &VehicleInteractiveParts::part_get_position);
    }

    int VehicleInteractiveParts::get_component_type() const {
        return VehicleComponentType::COMPONENT_PARTS;
    }

    void VehicleInteractiveParts::set_parts(const TypedArray<VehicleInteractivePart> &p_parts) {
        const Callable changed = callable_mp(this, &VehicleInteractiveParts::_on_part_changed);
        for (int index = 0; index < parts.size(); ++index) {
            const Ref<VehicleInteractivePart> part = parts[index];
            if (part.is_valid()) {
                part->disconnect("changed", changed);
            }
        }
        parts = p_parts;
        for (int index = 0; index < parts.size(); ++index) {
            const Ref<VehicleInteractivePart> part = parts[index];
            if (part.is_valid()) {
                part->connect("changed", changed);
            }
        }
        _on_part_changed();
    }

    /* A part's configuration changed, or the parts: the component's configuration applied anew, and
     * announced by the vehicle it is in */
    void VehicleInteractiveParts::_on_part_changed() {
        if (train_controller_node == nullptr) {
            _apply_configuration();
            return;
        }
        apply_config();
    }

    /* The motion of each part of its configuration, where each stands and goes kept - a part gone
     * gone with it, a new one standing at 0 */
    void VehicleInteractiveParts::_apply_configuration() {
        const HashMap<StringName, Motion> kept(motions);
        motions.clear();
        for (int index = 0; index < parts.size(); ++index) {
            const Ref<VehicleInteractivePart> part = parts[index];
            ERR_CONTINUE(part.is_null());
            const Motion *was = kept.getptr(part->get_part_name());
            Motion motion = was != nullptr ? *was : Motion();
            motion.states = part->get_states();
            motion.step = part->get_operating_time() > 0.0 ? 1.0 / part->get_operating_time() : 0.0;
            motions.insert(part->get_part_name(), motion);
        }
        for (int64_t index = moving.size() - 1; index >= 0; --index) {
            if (!motions.has(moving[index])) {
                moving.remove_at(index);
            }
        }
    }

    TypedArray<VehicleInteractivePart> VehicleInteractiveParts::get_parts() const {
        return parts;
    }

    void VehicleInteractiveParts::_register_commands() {
        register_command(toggle_command, callable_mp(this, &VehicleInteractiveParts::part_toggle));
        register_command(set_command, callable_mp(this, &VehicleInteractiveParts::part_set));
        VehicleComponent::_register_commands();
    }

    void VehicleInteractiveParts::_unregister_commands() {
        unregister_command(toggle_command);
        unregister_command(set_command);
        VehicleComponent::_unregister_commands();
    }

    void VehicleInteractiveParts::part_toggle(const StringName &p_part) {
        const Motion *motion = motions.getptr(p_part);
        ERR_FAIL_NULL_MSG(motion, vformat("The vehicle has no part %s.", p_part));
        // a part of a continuous position (no states) toggled between its ends
        const int intervals = MAX(motion->states, VehicleInteractivePart::DEFAULT_STATES) - 1;
        const double next = Math::round((motion->target * intervals) + 1.0) / intervals;
        _move(p_part, next > 1.0 + POSITION_EPSILON ? 0.0 : next);
    }

    void VehicleInteractiveParts::part_set(const StringName &p_part, const double p_position) {
        ERR_FAIL_COND_MSG(!motions.has(p_part), vformat("The vehicle has no part %s.", p_part));
        _move(p_part, CLAMP(p_position, 0.0, 1.0));
    }

    double VehicleInteractiveParts::part_get_position(const StringName &p_part) const {
        const Motion *motion = motions.getptr(p_part);
        return motion != nullptr ? motion->position : 0.0;
    }

    /* The part set on its way to p_target, ticked until it stands there */
    void VehicleInteractiveParts::_move(const StringName &p_part, const double p_target) {
        Motion &motion = motions[p_part];
        motion.target = p_target;
        if (!moving.has(p_part)) {
            moving.push_back(p_part);
        }
    }

    void VehicleInteractiveParts::_do_process_component(const double p_delta) {
        if (moving.is_empty()) {
            return;
        }
        VehicleServer *vehicles = VehicleServer::get_instance();
        const RID vehicle = train_controller_node != nullptr ? train_controller_node->get_rid() : RID();
        for (int64_t index = moving.size() - 1; index >= 0; --index) {
            const StringName &name = moving[index];
            Motion &motion = motions[name];
            // a part of no operating time stands at once where it goes
            const double travel = motion.step > 0.0 ? motion.step * p_delta : 1.0;
            motion.position = motion.position < motion.target ? MIN(motion.position + travel, motion.target)
                                                              : MAX(motion.position - travel, motion.target);
            if (vehicles != nullptr && vehicle.is_valid()) {
                vehicles->part_set_position(vehicle, name, motion.position);
            }
            if (Math::abs(motion.position - motion.target) < POSITION_EPSILON) {
                moving.remove_at(index);
            }
        }
    }

    void VehicleInteractiveParts::_fill_state_dictionary(Dictionary &p_state) const {
        Dictionary positions;
        for (const KeyValue<StringName, Motion> &entry: motions) {
            positions[entry.key] = entry.value.position;
        }
        p_state["part_positions"] = positions;
    }

    void VehicleInteractiveParts::_fill_config_dictionary(Dictionary &p_config) const {
        Array described;
        for (int index = 0; index < parts.size(); ++index) {
            const Ref<VehicleInteractivePart> part = parts[index];
            if (part.is_null()) {
                continue;
            }
            Dictionary values;
            values["name"] = part->get_part_name();
            values["caption"] = part->get_caption();
            values["states"] = part->get_states();
            values["operating_time"] = part->get_operating_time();
            values["axis"] = part->get_axis();
            values["opening_angle"] = part->get_opening_angle();
            values["limits"] = part->get_limits();
            described.append(values);
        }
        p_config["interactive_parts"] = described;
    }
} // namespace godot
