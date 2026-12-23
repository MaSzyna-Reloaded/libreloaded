#include "RailVehicleDoors.hpp"
#include "vehicles/base/VehicleServer.hpp"
#include "vehicles/rail/RailVehicleServer.hpp"

#include <godot_cpp/variant/utility_functions.hpp>

namespace godot {
    namespace {
        /* The request along the trainset's control line, and the line it goes along */
        const char *const DOORS_REQUEST_COMMAND = "doors_request";
        constexpr int64_t DOORS_REQUEST_LINE = RailVehicleController::COUPLING_FLAG_CONTROL;
        /* A door part's id: door.<side>.<n> (the model format's vehicle.door.<side>.<n>) */
        const char *const DOOR_ID_PREFIX = "door.";
        /* A step's id: doorstep.<side>.<n>, a mirror's: mirror.<end>.<side> (the model format's
         * vehicle.doorstep.<side>.<n>, vehicle.mirror.<end>.<side>) - parts no one operates, moved by
         * the doors */
        const char *const STEP_ID_PREFIX = "doorstep.";
        const char *const MIRROR_ID_PREFIX = "mirror.";
        const char *const END_FRONT = "front";
        const char *const DOOR_LEFT = "left";
        const char *const DOOR_RIGHT = "right";
        /* The channel of a part's animation (the model format's part.<id>.position) */
        const char *const DOOR_PART_CHANNEL = "part.%s.position";
    } // namespace

    const char *RailVehicleDoors::doors_opened_signal = "doors_opened";
    const char *RailVehicleDoors::doors_closed_signal = "doors_closed";
    const char *const RailVehicleDoors::DOOR_OPERATIONS[DOOR_OPERATION_COUNT] = {
            "toggle", "open", "close", "request_open", "request_close",
    };

    StringName RailVehicleDoors::door_part_id(const RailVehicleController::Side p_side, const int64_t p_number) {
        return vformat(
                "%s%s.%d", DOOR_ID_PREFIX, p_side == RailVehicleController::SIDE_LEFT ? DOOR_LEFT : DOOR_RIGHT,
                p_number);
    }

    StringName RailVehicleDoors::door_part_channel(const RailVehicleController::Side p_side, const int64_t p_number) {
        return vformat(DOOR_PART_CHANNEL, door_part_id(p_side, p_number));
    }

    void RailVehicleDoors::_bind_methods() {
        ADD_SIGNAL(MethodInfo(doors_opened_signal, PropertyInfo(Variant::INT, "side")));
        ADD_SIGNAL(MethodInfo(doors_closed_signal, PropertyInfo(Variant::INT, "side")));
        BIND_PROPERTY_W_HINT(RailVehicleDoors, Variant::INT, type, PROPERTY_HINT_ENUM, "Shift,Rotate,Fold,Plug");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, open_time, "open");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, open_speed, "open");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, close_speed, "close");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, max_shift);
        BIND_PROPERTY_W_HINT(
                RailVehicleDoors, Variant::INT, open_method, "open", PROPERTY_HINT_ENUM,
                "Passenger,Automatic,Driver,Conductor,Mixed");
        BIND_PROPERTY_W_HINT(
                RailVehicleDoors, Variant::INT, close_method, "close", PROPERTY_HINT_ENUM,
                "Passenger,Automatic,Driver,Conductor,Mixed");
        BIND_PROPERTY_W_HINT(RailVehicleDoors, Variant::INT, voltage, PROPERTY_HINT_ENUM, "Automatic,0V,12V,24V,110V");
        BIND_PROPERTY(RailVehicleDoors, Variant::BOOL, close_warning, "close");
        BIND_PROPERTY(RailVehicleDoors, Variant::BOOL, close_auto_close_warning, "close");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, open_delay, "open");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, close_delay, "close");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, open_with_permit, "open");
        BIND_PROPERTY(RailVehicleDoors, Variant::BOOL, has_lock);
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, max_shift_plug);
        BIND_PROPERTY_ARRAY(RailVehicleDoors, permit_list, "permit");
        BIND_PROPERTY(RailVehicleDoors, Variant::INT, permit_default, "permit");
        BIND_PROPERTY(RailVehicleDoors, Variant::BOOL, close_auto_close_remote, "close");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, close_auto_close_velocity, "close");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, platform_max_speed, "platform");
        BIND_PROPERTY_W_HINT(
                RailVehicleDoors, Variant::INT, platform_type, "platform", PROPERTY_HINT_ENUM, "Shift,Rotate");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, platform_max_shift, "platform");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, platform_speed, "platform");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, mirror_max_shift, "mirror");
        BIND_PROPERTY(RailVehicleDoors, Variant::FLOAT, mirror_close_velocity, "mirror");
        BIND_PROPERTY(RailVehicleDoors, Variant::BOOL, permit_required, "permit");
        BIND_PROPERTY_W_HINT(
                RailVehicleDoors, Variant::INT, permit_light_blinking, "permit", PROPERTY_HINT_ENUM,
                "Continuous light,Flashing on permission w/step,Flashing on permission,Flashing always");
        ClassDB::bind_method(D_METHOD("request_doors", "open", "side"), &RailVehicleDoors::request_doors);
        ClassDB::bind_method(D_METHOD("next_permit_preset"), &RailVehicleDoors::next_permit_preset);
        ClassDB::bind_method(D_METHOD("previous_permit_preset"), &RailVehicleDoors::previous_permit_preset);
        ClassDB::bind_method(D_METHOD("permit_step", "state"), &RailVehicleDoors::permit_step);
        ClassDB::bind_method(D_METHOD("permit_doors", "state", "side"), &RailVehicleDoors::permit_doors);
        ClassDB::bind_method(D_METHOD("operate_doors", "state", "side"), &RailVehicleDoors::operate_doors);
        ClassDB::bind_method(
                D_METHOD("operate_doors_locally", "state", "side"), &RailVehicleDoors::operate_doors_locally);
        ClassDB::bind_method(D_METHOD("door_lock", "state"), &RailVehicleDoors::door_lock);
        ClassDB::bind_method(D_METHOD("door_remote_control", "state"), &RailVehicleDoors::door_remote_control);
        ClassDB::bind_method(D_METHOD("signal_departure", "state"), &RailVehicleDoors::signal_departure);
        ClassDB::bind_method(D_METHOD("forbid_mirrors", "state"), &RailVehicleDoors::forbid_mirrors);


        BIND_ENUM_CONSTANT(PERMIT_LIGHT_CONTINUOUS);
        BIND_ENUM_CONSTANT(PERMIT_LIGHT_FLASHING_ON_PERMISSION_WITH_STEP);
        BIND_ENUM_CONSTANT(PERMIT_LIGHT_FLASHING_ON_PERMISSION);
        BIND_ENUM_CONSTANT(PERMIT_LIGHT_FLASHING_ALWAYS);

        BIND_ENUM_CONSTANT(PLATFORM_TYPE_SHIFT);
        BIND_ENUM_CONSTANT(PLATFORM_TYPE_ROTATE);


        BIND_ENUM_CONSTANT(CONTROLS_PASSENGER)
        BIND_ENUM_CONSTANT(CONTROLS_AUTOMATIC)
        BIND_ENUM_CONSTANT(CONTROLS_DRIVER)
        BIND_ENUM_CONSTANT(CONTROLS_CONDUCTOR)
        BIND_ENUM_CONSTANT(CONTROLS_MIXED)

        BIND_ENUM_CONSTANT(VOLTAGE_AUTO)
        BIND_ENUM_CONSTANT(VOLTAGE_0)
        BIND_ENUM_CONSTANT(VOLTAGE_12)
        BIND_ENUM_CONSTANT(VOLTAGE_24)
        BIND_ENUM_CONSTANT(VOLTAGE_110)

        BIND_ENUM_CONSTANT(TYPE_SHIFT)
        BIND_ENUM_CONSTANT(TYPE_ROTATE)
        BIND_ENUM_CONSTANT(TYPE_FOLD)
        BIND_ENUM_CONSTANT(TYPE_PLUG)

        ClassDB::bind_method(D_METHOD("get_permit_preset"), &RailVehicleDoors::get_permit_preset);
        ClassDB::bind_method(D_METHOD("get_locked"), &RailVehicleDoors::get_locked);
        ClassDB::bind_method(D_METHOD("get_lock_enabled"), &RailVehicleDoors::get_lock_enabled);
        ClassDB::bind_method(D_METHOD("get_step_enabled"), &RailVehicleDoors::get_step_enabled);
        ClassDB::bind_method(D_METHOD("get_open_control"), &RailVehicleDoors::get_open_control);
        ClassDB::bind_method(D_METHOD("get_left_open"), &RailVehicleDoors::get_left_open);
        ClassDB::bind_method(D_METHOD("get_left_closed"), &RailVehicleDoors::get_left_closed);
        ClassDB::bind_method(D_METHOD("get_left_door_closed"), &RailVehicleDoors::get_left_door_closed);
        ClassDB::bind_method(D_METHOD("get_left_open_permit"), &RailVehicleDoors::get_left_open_permit);
        ClassDB::bind_method(D_METHOD("get_left_local_open"), &RailVehicleDoors::get_left_local_open);
        ClassDB::bind_method(D_METHOD("get_left_remote_open"), &RailVehicleDoors::get_left_remote_open);
        ClassDB::bind_method(D_METHOD("get_left_position"), &RailVehicleDoors::get_left_position);
        ClassDB::bind_method(D_METHOD("get_left_position_normalized"), &RailVehicleDoors::get_left_position_normalized);
        ClassDB::bind_method(D_METHOD("get_left_operating"), &RailVehicleDoors::get_left_operating);
        ClassDB::bind_method(D_METHOD("get_left_step_position"), &RailVehicleDoors::get_left_step_position);
        ClassDB::bind_method(D_METHOD("get_left_step_operating"), &RailVehicleDoors::get_left_step_operating);
        ClassDB::bind_method(D_METHOD("get_right_open"), &RailVehicleDoors::get_right_open);
        ClassDB::bind_method(D_METHOD("get_right_closed"), &RailVehicleDoors::get_right_closed);
        ClassDB::bind_method(D_METHOD("get_right_door_closed"), &RailVehicleDoors::get_right_door_closed);
        ClassDB::bind_method(D_METHOD("get_right_open_permit"), &RailVehicleDoors::get_right_open_permit);
        ClassDB::bind_method(D_METHOD("get_right_local_open"), &RailVehicleDoors::get_right_local_open);
        ClassDB::bind_method(D_METHOD("get_right_remote_open"), &RailVehicleDoors::get_right_remote_open);
        ClassDB::bind_method(D_METHOD("get_right_position"), &RailVehicleDoors::get_right_position);
        ClassDB::bind_method(
                D_METHOD("get_right_position_normalized"), &RailVehicleDoors::get_right_position_normalized);
        ClassDB::bind_method(D_METHOD("get_right_operating"), &RailVehicleDoors::get_right_operating);
        ClassDB::bind_method(D_METHOD("get_right_step_position"), &RailVehicleDoors::get_right_step_position);
        ClassDB::bind_method(D_METHOD("get_right_step_operating"), &RailVehicleDoors::get_right_step_operating);
        ClassDB::bind_method(D_METHOD("get_mirror_left_position"), &RailVehicleDoors::get_mirror_left_position);
        ClassDB::bind_method(D_METHOD("get_mirror_right_position"), &RailVehicleDoors::get_mirror_right_position);
        ClassDB::bind_method(D_METHOD("get_mirrors_forbidden"), &RailVehicleDoors::get_mirrors_forbidden);
        ClassDB::bind_method(D_METHOD("get_departure_signal"), &RailVehicleDoors::get_departure_signal);
        ClassDB::bind_method(
                D_METHOD("get_departure_signal_sounding"), &RailVehicleDoors::get_departure_signal_sounding);
        ClassDB::bind_method(D_METHOD("get_remote_only"), &RailVehicleDoors::get_remote_only);
    }

    void RailVehicleDoors::_register_commands() {
        register_command("doors_next_permit_preset", callable_mp(this, &RailVehicleDoors::next_permit_preset));
        register_command("doors_previous_permit_preset", callable_mp(this, &RailVehicleDoors::previous_permit_preset));
        register_command("doors_permit_step", callable_mp(this, &RailVehicleDoors::permit_step));
        register_command(
                "doors_left_permit",
                callable_mp(this, &RailVehicleDoors::permit_doors).bind(RailVehicleController::SIDE_LEFT));
        register_command(
                "doors_right_permit",
                callable_mp(this, &RailVehicleDoors::permit_doors).bind(RailVehicleController::SIDE_RIGHT));
        register_command(
                "doors_left",
                callable_mp(this, &RailVehicleDoors::operate_doors).bind(RailVehicleController::SIDE_LEFT));
        register_command(
                "doors_right",
                callable_mp(this, &RailVehicleDoors::operate_doors).bind(RailVehicleController::SIDE_RIGHT));
        register_command(
                "doors_left_local",
                callable_mp(this, &RailVehicleDoors::operate_doors_locally).bind(RailVehicleController::SIDE_LEFT));
        register_command(
                "doors_right_local",
                callable_mp(this, &RailVehicleDoors::operate_doors_locally).bind(RailVehicleController::SIDE_RIGHT));
        register_command("doors_lock", callable_mp(this, &RailVehicleDoors::door_lock));
        register_command("doors_remote_control", callable_mp(this, &RailVehicleDoors::door_remote_control));
        register_command("doors_departure_signal", callable_mp(this, &RailVehicleDoors::signal_departure));
        register_command("mirrors_forbid", callable_mp(this, &RailVehicleDoors::forbid_mirrors));
        register_command(DOORS_REQUEST_COMMAND, callable_mp(this, &RailVehicleDoors::_on_doors_request));
        for (int64_t operation = 0; operation < DOOR_OPERATION_COUNT; ++operation) {
            register_interactive_part_operation(
                    DOOR_OPERATIONS[operation], _door_operation_callable(static_cast<DoorOperation>(operation)));
        }
    }

    void RailVehicleDoors::_unregister_commands() {
        unregister_command("doors_next_permit_preset");
        unregister_command("doors_previous_permit_preset");
        unregister_command("doors_permit_step");
        unregister_command("doors_left_permit");
        unregister_command("doors_right_permit");
        unregister_command("doors_left");
        unregister_command("doors_right");
        unregister_command("doors_left_local");
        unregister_command("doors_right_local");
        unregister_command("doors_lock");
        unregister_command("doors_remote_control");
        unregister_command("doors_departure_signal");
        unregister_command("mirrors_forbid");
        unregister_command(DOORS_REQUEST_COMMAND);
        for (int64_t operation = 0; operation < DOOR_OPERATION_COUNT; ++operation) {
            unregister_interactive_part_operation(
                    DOOR_OPERATIONS[operation], _door_operation_callable(static_cast<DoorOperation>(operation)));
        }
    }

    bool RailVehicleDoors::_side_of(const String &p_word, RailVehicleController::Side &p_side) {
        if (p_word == DOOR_LEFT) {
            p_side = RailVehicleController::SIDE_LEFT;
            return true;
        }
        if (p_word == DOOR_RIGHT) {
            p_side = RailVehicleController::SIDE_RIGHT;
            return true;
        }
        return false;
    }

    const RailVehicleDoors::PartKind &RailVehicleDoors::_part_kind(const StringName &p_id) const {
        if (const PartKind *known = part_kinds.getptr(p_id); known != nullptr) {
            return *known;
        }
        const String id = p_id;
        PartKind kind;
        if (id.begins_with(DOOR_ID_PREFIX) && _side_of(id.trim_prefix(DOOR_ID_PREFIX).get_slice(".", 0), kind.side)) {
            kind.kind = PartKind::DOOR;
        } else if (
                id.begins_with(STEP_ID_PREFIX) &&
                _side_of(id.trim_prefix(STEP_ID_PREFIX).get_slice(".", 0), kind.side)) {
            kind.kind = PartKind::STEP;
        } else if (
                const String mirror = id.trim_prefix(MIRROR_ID_PREFIX);
                id.begins_with(MIRROR_ID_PREFIX) && _side_of(mirror.get_slice(".", 1), kind.side)) {
            kind.kind = PartKind::MIRROR;
            kind.front = mirror.get_slice(".", 0) == END_FRONT;
        }
        return part_kinds.insert(p_id, kind)->value;
    }

    bool RailVehicleDoors::_door_side(const StringName &p_id, RailVehicleController::Side &p_side) const {
        const PartKind &kind = _part_kind(p_id);
        if (kind.kind != PartKind::DOOR) {
            return false;
        }
        p_side = kind.side;
        return true;
    }

    bool RailVehicleDoors::_moved_part_level(const StringName &p_id, double &p_level) const {
        const PartKind &kind = _part_kind(p_id);
        if (kind.kind == PartKind::STEP) {
            p_level = kind.side == RailVehicleController::SIDE_LEFT ? get_left_step_position()
                                                                    : get_right_step_position();
            return true;
        }
        if (kind.kind != PartKind::MIRROR) {
            return false;
        }
        // out at the end whose cab is driven (DynObj.cpp:4207-4236)
        const RailVehicleController *controller = get_rail_vehicle_controller();
        const RailVehicleCabinKind::Kind end = kind.front ? RailVehicleCabinKind::RAIL_VEHICLE_CABIN_FRONT
                                                          : RailVehicleCabinKind::RAIL_VEHICLE_CABIN_REAR;
        const bool driven = controller != nullptr && controller->get_active_cabin_kind() == end;
        const double out = kind.side == RailVehicleController::SIDE_LEFT ? get_mirror_left_position()
                                                                         : get_mirror_right_position();
        p_level = driven ? out : 0.0;
        return true;
    }

    RailVehicleController::Side RailVehicleDoors::_trainset_side(const RailVehicleController::Side p_side) const {
        const RailVehicleServer *rail_vehicles = RailVehicleServer::get_instance();
        const RailVehicleController *controller = get_rail_vehicle_controller();
        if (rail_vehicles == nullptr || controller == nullptr) {
            return p_side;
        }
        const RID vehicle = controller->get_rid();
        if (!rail_vehicles->vehicle_get_trainset(vehicle).is_valid() ||
            !rail_vehicles->vehicle_is_reversed_in_trainset(vehicle)) {
            return p_side;
        }
        return p_side == RailVehicleController::SIDE_LEFT ? RailVehicleController::SIDE_RIGHT
                                                          : RailVehicleController::SIDE_LEFT;
    }

    Callable RailVehicleDoors::_door_operation_callable(const DoorOperation p_operation) {
        return callable_mp(this, &RailVehicleDoors::_door_operation).bind(int64_t(p_operation));
    }

    bool RailVehicleDoors::_worked_by_hand() const {
        const auto by_hand = [](const Controls p_controls) { return p_controls == CONTROLS_PASSENGER; };
        return by_hand(get_open_method()) && by_hand(get_close_method()) &&
               (get_voltage() == VOLTAGE_AUTO || get_voltage() == VOLTAGE_0);
    }

    /* A request taken by the vehicle first, then sent along its control line both ways, of the
     * side the trainset sees */
    bool RailVehicleDoors::_door_operation(
            const StringName &p_target, const StringName & /* p_part */, const int64_t p_operation) {
        RailVehicleController::Side side = RailVehicleController::SIDE_LEFT;
        if (!_door_side(p_target, side)) {
            return false;
        }
        const auto operation = static_cast<DoorOperation>(p_operation);
        if (operation == DOOR_OPERATION_REQUEST_OPEN || operation == DOOR_OPERATION_REQUEST_CLOSE) {
            const bool open = operation == DOOR_OPERATION_REQUEST_OPEN;
            request_doors(open, side);
            RailVehicleServer *rail_vehicles = RailVehicleServer::get_instance();
            const RailVehicleController *controller = get_rail_vehicle_controller();
            if (rail_vehicles != nullptr && controller != nullptr) {
                for (const RailVehicleController::CouplerEnd end:
                     {RailVehicleController::COUPLER_END_FRONT, RailVehicleController::COUPLER_END_REAR}) {
                    rail_vehicles->vehicle_send_line_command(
                            controller->get_rid(), end, DOORS_REQUEST_LINE, DOORS_REQUEST_COMMAND, open,
                            int64_t(_trainset_side(side)));
                }
            }
            return true;
        }
        // a door worked by hand alone follows its own channel
        if (_worked_by_hand()) {
            return false;
        }
        const bool open = side == RailVehicleController::SIDE_LEFT ? get_left_open() : get_right_open();
        operate_doors_locally(operation == DOOR_OPERATION_TOGGLE ? !open : operation == DOOR_OPERATION_OPEN, side);
        return true;
    }

    void RailVehicleDoors::_on_doors_request(const bool p_open, const int64_t p_trainset_side) {
        // the trainset's side turned back for a vehicle reversed in it
        request_doors(p_open, _trainset_side(static_cast<RailVehicleController::Side>(p_trainset_side)));
    }

    bool RailVehicleDoors::_door_parts_levels(
            const RailVehicleController::Side p_side, double &p_lowest, double &p_highest) const {
        const VehicleServer *vehicles = VehicleServer::get_instance();
        const RailVehicleController *controller = get_rail_vehicle_controller();
        if (vehicles == nullptr || controller == nullptr) {
            return false;
        }
        const RID vehicle = controller->get_rid();
        const Dictionary levels = vehicles->interactive_part_channel_get_levels(vehicle);
        const TypedArray<RID> parts = vehicles->interactive_part_list(vehicle);
        bool found = false;
        for (int64_t index = 0; index < parts.size(); ++index) {
            RailVehicleController::Side side = RailVehicleController::SIDE_LEFT;
            if (!_door_side(vehicles->interactive_part_get_id(vehicle, parts[index]), side) || side != p_side) {
                continue;
            }
            const double level = levels.get(vehicles->interactive_part_get_channel(vehicle, parts[index]), 0.0);
            if (!found || level < p_lowest) {
                p_lowest = level;
            }
            if (!found || level > p_highest) {
                p_highest = level;
            }
            found = true;
        }
        return found;
    }

    void RailVehicleDoors::_door_parts_set_level(const RailVehicleController::Side p_side, const double p_level) {
        VehicleServer *vehicles = VehicleServer::get_instance();
        const RailVehicleController *controller = get_rail_vehicle_controller();
        if (vehicles == nullptr || controller == nullptr) {
            return;
        }
        const RID vehicle = controller->get_rid();
        const TypedArray<RID> parts = vehicles->interactive_part_list(vehicle);
        for (int64_t index = 0; index < parts.size(); ++index) {
            RailVehicleController::Side side = RailVehicleController::SIDE_LEFT;
            const StringName channel = vehicles->interactive_part_get_channel(vehicle, parts[index]);
            if (_door_side(vehicles->interactive_part_get_id(vehicle, parts[index]), side) && side == p_side &&
                !channel.is_empty()) {
                vehicles->interactive_part_channel_set_level(vehicle, channel, p_level);
            }
        }
    }

    void RailVehicleDoors::_doors_update() {
        VehicleServer *vehicles = VehicleServer::get_instance();
        const RailVehicleController *controller = get_rail_vehicle_controller();
        if (vehicles == nullptr || controller == nullptr) {
            return;
        }
        const RID vehicle = controller->get_rid();
        const bool locked = get_locked();
        const bool permit_needed = get_permit_required();
        const bool by_hand = _worked_by_hand();
        const TypedArray<RID> parts = vehicles->interactive_part_list(vehicle);
        for (int64_t index = 0; index < parts.size(); ++index) {
            const RID part = parts[index];
            const StringName id = vehicles->interactive_part_get_id(vehicle, part);
            // a step or a mirror where the doors have it now
            if (double level = 0.0; _moved_part_level(id, level)) {
                const StringName moved = vehicles->interactive_part_get_channel(vehicle, part);
                if (!moved.is_empty()) {
                    vehicles->interactive_part_channel_set_level(vehicle, moved, level);
                }
                continue;
            }
            RailVehicleController::Side side = RailVehicleController::SIDE_LEFT;
            if (!_door_side(id, side)) {
                continue;
            }
            const bool left = side == RailVehicleController::SIDE_LEFT;
            const bool permitted = left ? get_left_open_permit() : get_right_open_permit();
            vehicles->interactive_part_set_locked(vehicle, part, locked || (permit_needed && !permitted));
            const StringName channel = vehicles->interactive_part_get_channel(vehicle, part);
            if (!channel.is_empty() && !by_hand) {
                vehicles->interactive_part_channel_set_level(
                        vehicle, channel, left ? get_left_position_normalized() : get_right_position_normalized());
            }
        }
    }
} // namespace godot
