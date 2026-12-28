#include "RailVehicleServer.hpp"
#include "utils/ReloadedProjectSetting.hpp"
#include "vehicles/base/VehicleComponent.hpp"
#include "vehicles/rail/RailVehicleBrake.hpp"
#include "vehicles/rail/RailVehicleController.hpp"
#include "vehicles/rail/RailVehicleEngine.hpp"
#include "vehicles/rail/RailVehicleEnginePowerSource.hpp"
#include "vehicles/rail/RailVehicleMasterController.hpp"
#include "vehicles/rail/RailVehiclePantographs.hpp"
#include "vehicles/rail/RailVehiclePowerSupply.hpp"
#include "vehicles/rail/RailVehicleRadio.hpp"
#include "vehicles/rail/RailVehicleTrainsetClassifier.hpp"
#include "vehicles/rail/RailVehicleWheels.hpp"

#include "logging/GameLog.hpp"
#include "radio/RadioServer.hpp"
#include "simulation/SimulationServer.hpp"
#include "traction/TractionServer.hpp"
#include "utils/RIDHash.hpp"
#include "vehicles/base/VehicleController.hpp"
#include "vehicles/base/VehicleServer.hpp"

#include <godot_cpp/classes/curve3d.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <tuple>

namespace godot {
    namespace {
        /* The model format's channels of the lights, by LightEnd and by LightType in their order: the
         * ends, the headlights' sides (upper, left, right), the red markers'
         * (left, right) and the high beams' (left, right) */
        constexpr int ENDS = 2;
        constexpr int HEADLIGHT_SIDES = 3;
        constexpr int REDMARKER_SIDES = 2;
        constexpr int HIGH_BEAM_SIDES = 2;
        const char *const HEADLIGHT_CHANNELS[ENDS][HEADLIGHT_SIDES] = {
                {"headlight.front.upper.level", "headlight.front.left.level", "headlight.front.right.level"},
                {"headlight.rear.upper.level", "headlight.rear.left.level", "headlight.rear.right.level"}};
        const char *const REDMARKER_CHANNELS[ENDS][REDMARKER_SIDES] = {
                {"redmarker.front.left.level", "redmarker.front.right.level"},
                {"redmarker.rear.left.level", "redmarker.rear.right.level"}};
        const char *const HIGH_BEAM_CHANNELS[ENDS][HIGH_BEAM_SIDES] = {
                {"highbeam.front.left.level", "highbeam.front.right.level"},
                {"highbeam.rear.left.level", "highbeam.rear.right.level"}};
        const char *const CAB_LIGHT_CHANNELS[ENDS] = {"cab.front.level", "cab.rear.level"};
        const char *const INTERIOR_CHANNEL = "interior.level";
        /* The model format's channel of an engine's exhaust, of its number */
        const char *const EXHAUST_CHANNEL = "engine.exhaust.%d.output";
    } // namespace

    const char *RailVehicleServer::vehicle_placed_signal = "vehicle_placed";
    const char *RailVehicleServer::vehicle_placement_changed_signal = "vehicle_placement_changed";
    const char *RailVehicleServer::trainset_created_signal = "trainset_created";
    const char *RailVehicleServer::trainset_freed_signal = "trainset_freed";
    const char *RailVehicleServer::trainset_vehicles_changed_signal = "trainset_vehicles_changed";
    const char *RailVehicleServer::trainset_head_changed_signal = "trainset_head_changed";
    const char *RailVehicleServer::trainset_split_signal = "trainset_split";
    const char *RailVehicleServer::trainset_merged_signal = "trainset_merged";
    const char *RailVehicleServer::vehicle_derailed_signal = "vehicle_derailed";
    const char *RailVehicleServer::vehicle_driver_cabin_changed_signal = "vehicle_driver_cabin_changed";
    const char *RailVehicleServer::coupler_attached_signal = "coupler_attached";
    const char *RailVehicleServer::vehicle_line_command_received_signal = "vehicle_line_command_received";
    const char *RailVehicleServer::coupler_detached_signal = "coupler_detached";
    const char *RailVehicleServer::coupler_adapter_attached_signal = "coupler_adapter_attached";
    const char *RailVehicleServer::coupler_adapter_removed_signal = "coupler_adapter_removed";
    const char *RailVehicleServer::vehicle_emergency_signal_received_signal = "vehicle_emergency_signal_received";
    const char *RailVehicleServer::pantograph_contact_lost_signal = "pantograph_contact_lost";

    RailVehicleServer::RailVehicleServer() {
        singleton = this;
        classifier.instantiate();
        ProjectSettings *settings = ProjectSettings::get_singleton();
        diagnostics = settings->get_setting(DIAGNOSTICS_SETTING);
        settings->connect("settings_changed", callable_mp(this, &RailVehicleServer::_on_project_settings_changed));
        // the vehicle is VehicleServer's: freed there, it leaves the route; driven by another
        // controller, that one is stepped
        VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL(vehicle_server);
        vehicle_server->connect(
                VehicleServer::vehicle_freed_signal, callable_mp(this, &RailVehicleServer::vehicle_detach));
        vehicle_server->connect(
                VehicleServer::vehicle_controller_changed_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_controller_changed));
        vehicle_server->connect(
                VehicleServer::vehicle_configured_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_configured));
        vehicle_server->connect(
                VehicleServer::vehicle_config_changed_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_config_changed));
        // who drives from which cabin is the controller's occupied cab
        vehicle_server->connect(
                VehicleServer::cabin_person_entered_signal,
                callable_mp(this, &RailVehicleServer::_on_cabin_person_entered));
        vehicle_server->connect(
                VehicleServer::cabin_person_left_signal, callable_mp(this, &RailVehicleServer::_on_cabin_person_left));
        vehicle_server->connect(
                VehicleServer::cabin_person_role_changed_signal,
                callable_mp(this, &RailVehicleServer::_on_cabin_person_role_changed));
        vehicle_server->connect(
                VehicleServer::cabin_person_moved_signal,
                callable_mp(this, &RailVehicleServer::_on_cabin_person_moved));
        vehicle_server->connect(
                VehicleServer::vehicle_cabin_detached_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_cabin_detached));
        // where a neighbour scan goes depends on the switches and the network
        TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL(tracks);
        tracks->connect(
                TrackServer::switch_active_track_changed_signal,
                callable_mp(this, &RailVehicleServer::_on_switch_active_track_changed));
        tracks->connect(
                TrackServer::tracks_changed_signal, callable_mp(this, &RailVehicleServer::_on_topology_changed));
        tracks->connect(
                TrackServer::topology_changed_signal, callable_mp(this, &RailVehicleServer::_on_topology_changed));
        tracks->connect(
                TrackServer::track_curves_changed_signal,
                callable_mp(this, &RailVehicleServer::_on_track_curves_changed));
    }

    RailVehicleServer::~RailVehicleServer() {
        singleton = nullptr;
    }

    void RailVehicleServer::project_settings_register() {
        ReloadedProjectSetting::add(DIAGNOSTICS_SETTING, DIAGNOSTICS_DEFAULT, Variant::BOOL);
    }

    StringName RailVehicleServer::lamp_get_channel(
            const RailVehicleLighting::LightEnd p_end, const RailVehicleLighting::LightType p_type) const {
        if (p_type <= RailVehicleLighting::LIGHT_TYPE_HEADLIGHT_RIGHT) {
            return HEADLIGHT_CHANNELS[p_end][p_type];
        }
        if (p_type >= RailVehicleLighting::LIGHT_TYPE_HIGH_BEAM_LEFT) {
            return HIGH_BEAM_CHANNELS[p_end][p_type - RailVehicleLighting::LIGHT_TYPE_HIGH_BEAM_LEFT];
        }
        return REDMARKER_CHANNELS[p_end][p_type - RailVehicleLighting::LIGHT_TYPE_REDMARKER_LEFT];
    }

    StringName RailVehicleServer::interior_light_get_channel() const {
        return INTERIOR_CHANNEL;
    }

    StringName RailVehicleServer::cab_light_get_channel(const RailVehicleCabinKind::Kind p_cabin_kind) const {
        if (p_cabin_kind == RailVehicleCabinKind::RAIL_VEHICLE_CABIN_FRONT) {
            return CAB_LIGHT_CHANNELS[RailVehicleLighting::LIGHT_END_FRONT];
        }
        if (p_cabin_kind == RailVehicleCabinKind::RAIL_VEHICLE_CABIN_REAR) {
            return CAB_LIGHT_CHANNELS[RailVehicleLighting::LIGHT_END_REAR];
        }
        return StringName();
    }

    StringName RailVehicleServer::exhaust_get_channel(const int p_exhaust) const {
        return vformat(EXHAUST_CHANNEL, p_exhaust);
    }

    void RailVehicleServer::_bind_methods() {
        ClassDB::bind_method(D_METHOD("exhaust_get_channel", "exhaust"), &RailVehicleServer::exhaust_get_channel);
        ClassDB::bind_method(D_METHOD("lamp_get_channel", "end", "type"), &RailVehicleServer::lamp_get_channel);
        ClassDB::bind_method(D_METHOD("interior_light_get_channel"), &RailVehicleServer::interior_light_get_channel);
        ClassDB::bind_method(
                D_METHOD("cab_light_get_channel", "cabin_kind"), &RailVehicleServer::cab_light_get_channel);
        ClassDB::bind_method(D_METHOD("trainset_create"), &RailVehicleServer::trainset_create);
        ClassDB::bind_method(D_METHOD("trainset_free", "trainset"), &RailVehicleServer::trainset_free);
        ClassDB::bind_method(D_METHOD("trainset_set_name", "trainset", "name"), &RailVehicleServer::trainset_set_name);
        ClassDB::bind_method(D_METHOD("trainset_get_name", "trainset"), &RailVehicleServer::trainset_get_name);
        ClassDB::bind_method(
                D_METHOD("trainset_set_track", "trainset", "track", "offset"), &RailVehicleServer::trainset_set_track);
        ClassDB::bind_method(D_METHOD("trainset_clear", "trainset"), &RailVehicleServer::trainset_clear);
        ClassDB::bind_method(
                D_METHOD("trainset_add_vehicle", "trainset", "vehicle", "direction", "gap", "coupling_mode"),
                &RailVehicleServer::trainset_add_vehicle);
        ClassDB::bind_method(D_METHOD("trainset_get_vehicles", "trainset"), &RailVehicleServer::trainset_get_vehicles);
        ClassDB::bind_method(D_METHOD("trainset_list"), &RailVehicleServer::trainset_list);
        ClassDB::bind_method(
                D_METHOD("trainset_set_description", "trainset", "description"),
                &RailVehicleServer::trainset_set_description);
        ClassDB::bind_method(
                D_METHOD("trainset_get_description", "trainset"), &RailVehicleServer::trainset_get_description);
        ClassDB::bind_method(
                D_METHOD("trainset_set_player_drivable", "trainset", "drivable"),
                &RailVehicleServer::trainset_set_player_drivable);
        ClassDB::bind_method(
                D_METHOD("trainset_is_player_drivable", "trainset"), &RailVehicleServer::trainset_is_player_drivable);
        ClassDB::bind_method(D_METHOD("trainset_get_mass", "trainset"), &RailVehicleServer::trainset_get_mass);
        ClassDB::bind_method(D_METHOD("trainset_get_length", "trainset"), &RailVehicleServer::trainset_get_length);
        ClassDB::bind_method(D_METHOD("vehicle_get_trainset", "vehicle"), &RailVehicleServer::vehicle_get_trainset);
        ClassDB::bind_method(D_METHOD("vehicle_is_standing", "vehicle"), &RailVehicleServer::vehicle_is_standing);
        ClassDB::bind_method(D_METHOD("vehicle_is_preparable", "vehicle"), &RailVehicleServer::vehicle_is_preparable);
        ClassDB::bind_method(D_METHOD("trainset_place", "trainset"), &RailVehicleServer::trainset_place);
        ClassDB::bind_method(D_METHOD("vehicle_attach", "vehicle"), &RailVehicleServer::vehicle_attach);
        ClassDB::bind_method(D_METHOD("vehicle_add_cabin", "vehicle", "kind"), &RailVehicleServer::vehicle_add_cabin);
        ClassDB::bind_method(D_METHOD("vehicle_get_cabin", "vehicle", "kind"), &RailVehicleServer::vehicle_get_cabin);
        ClassDB::bind_method(
                D_METHOD("vehicle_has_driving_cabin", "vehicle"), &RailVehicleServer::vehicle_has_driving_cabin);
        ClassDB::bind_method(D_METHOD("cabin_get_kind", "cabin"), &RailVehicleServer::cabin_get_kind);
        ClassDB::bind_method(
                D_METHOD("vehicle_get_driver_cabin", "vehicle"), &RailVehicleServer::vehicle_get_driver_cabin);
        ClassDB::bind_method(
                D_METHOD("vehicle_get_leading_cabin", "vehicle"), &RailVehicleServer::vehicle_get_leading_cabin);
        ClassDB::bind_method(
                D_METHOD("person_change_cabin", "person", "direction"), &RailVehicleServer::person_change_cabin);
        BIND_ENUM_CONSTANT(CABIN_CHANGE_FORWARD);
        BIND_ENUM_CONSTANT(CABIN_CHANGE_BACKWARD);
        BIND_ENUM_CONSTANT(PANTOGRAPH_CONTACT_LOSS_NOT_REACHING);
        BIND_ENUM_CONSTANT(PANTOGRAPH_CONTACT_LOSS_NO_WIRE);
        BIND_ENUM_CONSTANT(PANTOGRAPH_CONTACT_LOSS_DEAD_WIRE);
        ClassDB::bind_method(D_METHOD("vehicle_detach", "vehicle"), &RailVehicleServer::vehicle_detach);
        ClassDB::bind_method(D_METHOD("vehicle_is_attached", "vehicle"), &RailVehicleServer::vehicle_is_attached);
        ClassDB::bind_method(
                D_METHOD("vehicle_set_type_name", "vehicle", "type_name"), &RailVehicleServer::vehicle_set_type_name);
        ClassDB::bind_method(D_METHOD("vehicle_get_type_name", "vehicle"), &RailVehicleServer::vehicle_get_type_name);
        ClassDB::bind_method(D_METHOD("load_set", "vehicle", "load_name", "load_amount"), &RailVehicleServer::load_set);
        ClassDB::bind_method(
                D_METHOD("vehicle_set_destination", "vehicle", "station", "track"),
                &RailVehicleServer::vehicle_set_destination, DEFVAL(RID()));
        ClassDB::bind_method(
                D_METHOD("vehicle_get_destination_station", "vehicle"),
                &RailVehicleServer::vehicle_get_destination_station);
        ClassDB::bind_method(
                D_METHOD("vehicle_get_destination_track", "vehicle"),
                &RailVehicleServer::vehicle_get_destination_track);
        ClassDB::bind_method(
                D_METHOD("load_add", "vehicle", "amount", "side", "load_name"), &RailVehicleServer::load_add,
                DEFVAL(String()));
        ClassDB::bind_method(D_METHOD("load_remove", "vehicle", "amount", "side"), &RailVehicleServer::load_remove);
        ClassDB::bind_method(D_METHOD("load_get_exchange_time", "vehicle"), &RailVehicleServer::load_get_exchange_time);
        ClassDB::bind_method(
                D_METHOD("vehicle_get_rids_in_rect", "rect"), &RailVehicleServer::vehicle_get_rids_in_rect);
        ClassDB::bind_method(
                D_METHOD("vehicle_component_get", "vehicle", "type"), &RailVehicleServer::vehicle_component_get);
        ClassDB::bind_method(
                D_METHOD("coupler_attach", "vehicle", "end", "other", "other_end", "coupling"),
                &RailVehicleServer::coupler_attach);
        ClassDB::bind_method(
                D_METHOD("vehicle_get_coupled", "vehicle", "end", "flags"), &RailVehicleServer::vehicle_get_coupled);
        ClassDB::bind_method(
                D_METHOD("vehicle_send_line_command", "vehicle", "end", "flags", "command", "p1", "p2"),
                &RailVehicleServer::vehicle_send_line_command, DEFVAL(Variant()), DEFVAL(Variant()));
        ClassDB::bind_method(D_METHOD("vehicle_find_powered", "vehicle"), &RailVehicleServer::vehicle_find_powered);
        ClassDB::bind_method(
                D_METHOD("vehicle_find_pantograph_carrier", "vehicle"),
                &RailVehicleServer::vehicle_find_pantograph_carrier);

        ClassDB::bind_method(
                D_METHOD("vehicle_set_track", "vehicle", "track", "track_offset", "track_direction"),
                &RailVehicleServer::vehicle_set_track);
        ClassDB::bind_method(D_METHOD("vehicle_move", "vehicle", "distance"), &RailVehicleServer::vehicle_move);
        ClassDB::bind_method(
                D_METHOD("trainset_has_door_open", "trainset", "side"), &RailVehicleServer::trainset_has_door_open);
        ClassDB::bind_method(
                D_METHOD("trainset_has_step_extended", "trainset", "side"),
                &RailVehicleServer::trainset_has_step_extended);
        ClassDB::bind_method(
                D_METHOD("trainset_has_door_permit", "trainset", "side"), &RailVehicleServer::trainset_has_door_permit);
        ClassDB::bind_method(D_METHOD("trainset_get_head", "trainset"), &RailVehicleServer::trainset_get_head);
        ClassDB::bind_method(D_METHOD("trainset_get_type", "trainset"), &RailVehicleServer::trainset_get_type);
        ClassDB::bind_method(
                D_METHOD("trainset_set_classifier", "classifier"), &RailVehicleServer::trainset_set_classifier);
        ClassDB::bind_method(
                D_METHOD("vehicle_is_reversed_in_trainset", "vehicle"),
                &RailVehicleServer::vehicle_is_reversed_in_trainset);
        ClassDB::bind_method(
                D_METHOD("trainset_vehicle_get_direction", "vehicle"),
                &RailVehicleServer::trainset_vehicle_get_direction);
        ClassDB::bind_method(D_METHOD("coupler_connect", "vehicle", "end"), &RailVehicleServer::coupler_connect);
        ClassDB::bind_method(D_METHOD("coupler_disconnect", "vehicle", "end"), &RailVehicleServer::coupler_disconnect);
        ClassDB::bind_method(
                D_METHOD("coupler_adapter_attach", "vehicle", "end"), &RailVehicleServer::coupler_adapter_attach);
        ClassDB::bind_method(
                D_METHOD("coupler_adapter_remove", "vehicle", "end"), &RailVehicleServer::coupler_adapter_remove);
        BIND_ENUM_CONSTANT(TRAINSET_TYPE_NONE);
        BIND_ENUM_CONSTANT(TRAINSET_TYPE_PASSENGER);
        BIND_ENUM_CONSTANT(TRAINSET_TYPE_CARGO);
        BIND_ENUM_CONSTANT(TRAINSET_TYPE_MIXED);
        ClassDB::bind_method(
                D_METHOD("vehicle_process_movement", "vehicle", "delta"), &RailVehicleServer::vehicle_process_movement);
        ClassDB::bind_method(
                D_METHOD("coupler_get_adapter_model", "vehicle", "end"), &RailVehicleServer::coupler_get_adapter_model);
        ClassDB::bind_method(
                D_METHOD("coupler_is_automatic", "vehicle", "end"), &RailVehicleServer::coupler_is_automatic);
        ClassDB::bind_method(
                D_METHOD("coupler_get_position", "vehicle", "end"), &RailVehicleServer::coupler_get_position);
        ClassDB::bind_method(
                D_METHOD("coupler_get_nearest", "vehicle", "position"), &RailVehicleServer::coupler_get_nearest);
        ClassDB::bind_method(
                D_METHOD("coupler_get_joinable_flags", "vehicle", "end"),
                &RailVehicleServer::coupler_get_joinable_flags);
        ClassDB::bind_method(
                D_METHOD("coupler_get_adapter_length", "vehicle", "end"),
                &RailVehicleServer::coupler_get_adapter_length);
        ClassDB::bind_method(
                D_METHOD("coupler_get_adapter_height", "vehicle", "end"),
                &RailVehicleServer::coupler_get_adapter_height);
        ClassDB::bind_method(
                D_METHOD("pantograph_get_position", "vehicle", "index"), &RailVehicleServer::pantograph_get_position);
        ClassDB::bind_method(
                D_METHOD("bogie_get_transform", "vehicle", "bogie"), &RailVehicleServer::bogie_get_transform);
        ClassDB::bind_method(
                D_METHOD("vehicle_get_track_position", "vehicle"), &RailVehicleServer::vehicle_get_track_position);
        ClassDB::bind_method(
                D_METHOD("vehicle_trace_route", "vehicle", "direction", "distance"),
                &RailVehicleServer::vehicle_trace_route);
        ClassDB::bind_method(
                D_METHOD("vehicle_find_vehicle", "vehicle", "end", "distance"),
                &RailVehicleServer::vehicle_find_vehicle);
        ClassDB::bind_method(
                D_METHOD("coupler_get_distance", "vehicle", "other"), &RailVehicleServer::coupler_get_distance);
        ClassDB::bind_method(D_METHOD("vehicle_get_curve", "vehicle"), &RailVehicleServer::vehicle_get_curve);

        ADD_SIGNAL(MethodInfo(vehicle_emergency_signal_received_signal, PropertyInfo(Variant::RID, "vehicle")));
        ADD_SIGNAL(MethodInfo(
                pantograph_contact_lost_signal, PropertyInfo(Variant::RID, "vehicle"),
                PropertyInfo(Variant::INT, "pantograph"),
                PropertyInfo(
                        Variant::INT, "cause", PROPERTY_HINT_NONE, "",
                        PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_CLASS_IS_ENUM,
                        "RailVehicleServer.PantographContactLoss")));
        for (const char *signal:
             {trainset_created_signal, trainset_freed_signal, trainset_vehicles_changed_signal,
              trainset_head_changed_signal}) {
            ADD_SIGNAL(MethodInfo(signal, PropertyInfo(Variant::RID, "trainset")));
        }
        ADD_SIGNAL(MethodInfo(
                trainset_split_signal, PropertyInfo(Variant::RID, "trainset"),
                PropertyInfo(Variant::RID, "new_trainset")));
        ADD_SIGNAL(MethodInfo(
                trainset_merged_signal, PropertyInfo(Variant::RID, "trainset"),
                PropertyInfo(Variant::RID, "absorbed")));
        ADD_SIGNAL(MethodInfo(
                vehicle_derailed_signal, PropertyInfo(Variant::RID, "vehicle"),
                PropertyInfo(
                        Variant::INT, "cause", PROPERTY_HINT_NONE, "",
                        PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_CLASS_IS_ENUM, "RailVehicleController.DerailCause")));
        ADD_SIGNAL(MethodInfo(
                vehicle_driver_cabin_changed_signal, PropertyInfo(Variant::RID, "vehicle"),
                PropertyInfo(Variant::RID, "cabin")));
        ADD_SIGNAL(MethodInfo(vehicle_placed_signal, PropertyInfo(Variant::RID, "vehicle")));
        ADD_SIGNAL(MethodInfo(vehicle_placement_changed_signal, PropertyInfo(Variant::RID, "vehicle")));
        const PropertyInfo coupling_flag(
                Variant::INT, "flag", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_CLASS_IS_BITFIELD,
                "RailVehicleController.CouplingFlags");
        ADD_SIGNAL(MethodInfo(coupler_attached_signal, PropertyInfo(Variant::RID, "vehicle"), coupling_flag));
        ADD_SIGNAL(MethodInfo(
                vehicle_line_command_received_signal, PropertyInfo(Variant::RID, "vehicle"),
                PropertyInfo(Variant::RID, "sender"), PropertyInfo(Variant::INT, "end"),
                PropertyInfo(Variant::STRING_NAME, "command")));
        ADD_SIGNAL(MethodInfo(coupler_detached_signal, PropertyInfo(Variant::RID, "vehicle"), coupling_flag));
        ADD_SIGNAL(MethodInfo(
                coupler_adapter_attached_signal, PropertyInfo(Variant::RID, "vehicle"),
                PropertyInfo(Variant::INT, "end")));
        ADD_SIGNAL(MethodInfo(
                coupler_adapter_removed_signal, PropertyInfo(Variant::RID, "vehicle"),
                PropertyInfo(Variant::INT, "end")));
    }


    Vector3 RailVehicleServer::pantograph_get_position(const RID &p_vehicle, const int p_index) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL_V(placement, Vector3());
        const RailVehicleController *controller = _get_controller(*placement);
        const Ref<RailVehiclePantographs> pantographs =
                controller != nullptr ? controller->get_rail_component(RailVehicleComponentType::COMPONENT_PANTOGRAPHS)
                                      : Ref<VehicleComponent>();
        if (pantographs.is_null() || p_index < 0 || p_index >= pantographs->get_pantograph_count()) {
            return {};
        }
        return pantographs->get_pantograph_position(p_index);
    }

    String RailVehicleServer::_track_position_text(const RID &p_vehicle) const {
        const TrackServer *tracks = TrackServer::get_instance();
        if (tracks == nullptr) {
            return String("unknown track");
        }
        const Dictionary position = vehicle_get_track_position(p_vehicle);
        const RID track = position.get("track_rid", RID());
        if (!track.is_valid()) {
            return String("no track");
        }
        const String name = tracks->track_get_name(track);
        return vformat(
                "%s at %.2f m", name.is_empty() ? String("(unnamed track)") : name,
                static_cast<double>(position.get("along", 0.0)));
    }

    Dictionary RailVehicleServer::_find_pantograph_wire(
            const RID &p_vehicle, Pantograph &p_pantograph, const int p_index, const Vector3 &p_position,
            const Transform3D &p_frame, const double p_half_width) {
        TractionServer *traction = TractionServer::get_instance();
        if (traction == nullptr) {
            /* "No wire in reach", the answer the search gives when it finds none: an absent height
             * would read as 0.0 - "the wire is right here" - and fold the pantograph */
            Dictionary missing;
            missing["rid"] = RID();
            missing["height"] = INFINITY;
            return missing;
        }
        const Vector3 contact_point = p_frame.xform(p_position);
        const Vector3 up = p_frame.basis.get_column(1);
        const Vector3 forward = -p_frame.basis.get_column(2);
        const Vector3 left = -p_frame.basis.get_column(0);
        /* The wire it was on is followed: running off the end of a span is not a loss of contact,
         * the neighbouring span is reached along the chain in the same step (DynObj.cpp:8742-8770).
         * Its height is taken anew every step - a kept height made the wire step up and down. */
        if (p_pantograph.wire.is_valid()) {
            const Dictionary followed = traction->wire_follow_above(
                    p_pantograph.wire, contact_point, up, forward, left, p_half_width, PANTOGRAPH_HORN_WIDTH);
            if (RID(followed["rid"]).is_valid()) {
                p_pantograph.wire = followed["rid"];
                return followed;
            }
        }
        // the chain ran out: the region is searched as update_traction() does (DynObj.cpp:8799)
        const Dictionary found = traction->wire_find_above_with_height(
                contact_point, up, forward, left, p_half_width, PANTOGRAPH_HORN_WIDTH);
        /* A pantograph that had a wire and now has none is a loss of line voltage that trips the
         * main switch; the original reports it with the place (scene.cpp:112, "Bad traction"), the
         * only way to tell a hole in the scenery's wiring from a defect in this search. */
        if (const VehicleServer *vehicle_server = VehicleServer::get_instance();
            p_pantograph.wire.is_valid() && !RID(found["rid"]).is_valid() && vehicle_server != nullptr) {
            UtilityFunctions::push_warning(
                    vformat("Bad traction: %s lost the wire under pantograph %d - %s, %v",
                            vehicle_server->vehicle_get_id(p_vehicle), p_index, _track_position_text(p_vehicle),
                            contact_point));
        }
        p_pantograph.wire = found["rid"];
        return found;
    }

    RailVehicleController *RailVehicleServer::_get_controller(const VehiclePlacement &p_placement) const {
        return p_placement.controller.ptr();
    }

    void RailVehicleServer::vehicle_attach(const RID &p_vehicle) {
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL(vehicle_server);
        ERR_FAIL_COND_MSG(!vehicle_server->vehicle_exists(p_vehicle), "Not a vehicle of VehicleServer");
        if (vehicles.has(p_vehicle)) {
            return;
        }
        VehiclePlacement &placement = vehicles.insert(p_vehicle, VehiclePlacement())->value;
        placement.controller = vehicle_server->vehicle_get_controller(p_vehicle);
        _connect_relays(p_vehicle, placement);
        _update_driver_cabin(p_vehicle);
    }

    bool RailVehicleServer::vehicle_is_attached(const RID &p_vehicle) const {
        return vehicles.has(p_vehicle);
    }

    void RailVehicleServer::vehicle_set_type_name(const RID &p_vehicle, const String &p_type_name) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        placement->type_name = p_type_name;
        if (RailVehicleController *controller = _get_controller(*placement); controller != nullptr) {
            controller->set_type_name(p_type_name);
        }
    }

    String RailVehicleServer::vehicle_get_type_name(const RID &p_vehicle) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        return placement != nullptr ? placement->type_name : String();
    }

    void RailVehicleServer::load_set(const RID &p_vehicle, const String &p_load_name, const double p_load_amount) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        placement->load_name = p_load_name;
        placement->load_amount = p_load_amount;
        if (RailVehicleController *controller = _get_controller(*placement); controller != nullptr) {
            controller->set_load_name(p_load_name);
            controller->set_load_amount(p_load_amount);
        }
    }

    void RailVehicleServer::vehicle_set_destination(const RID &p_vehicle, const RID &p_station, const RID &p_track) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        placement->destination_station = p_station;
        placement->destination_track = p_station.is_valid() ? p_track : RID();
    }

    RID RailVehicleServer::vehicle_get_destination_station(const RID &p_vehicle) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL_V(placement, RID());
        return placement->destination_station;
    }

    RID RailVehicleServer::vehicle_get_destination_track(const RID &p_vehicle) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL_V(placement, RID());
        return placement->destination_track;
    }

    RailVehicleLoad *RailVehicleServer::_get_load(const RID &p_vehicle) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        return controller != nullptr ? Object::cast_to<RailVehicleLoad>(
                                               controller->get_component(VehicleComponentType::COMPONENT_LOAD).ptr())
                                     : nullptr;
    }

    void RailVehicleServer::load_add(
            const RID &p_vehicle, const double p_amount, const RailVehicleLoad::PlatformSide p_side,
            const String &p_load_name) {
        RailVehicleLoad *load = _get_load(p_vehicle);
        ERR_FAIL_NULL_MSG(load, "The vehicle carries no load");
        load->load_add(p_amount, p_side, p_load_name);
    }

    void RailVehicleServer::load_remove(
            const RID &p_vehicle, const double p_amount, const RailVehicleLoad::PlatformSide p_side) {
        RailVehicleLoad *load = _get_load(p_vehicle);
        ERR_FAIL_NULL_MSG(load, "The vehicle carries no load");
        load->load_remove(p_amount, p_side);
    }

    double RailVehicleServer::load_get_exchange_time(const RID &p_vehicle) const {
        const RailVehicleLoad *load = _get_load(p_vehicle);
        return load != nullptr ? load->get_load_exchange_time() : 0.0;
    }

    void RailVehicleServer::_on_load_add_command(const double p_amount, const int p_side, const RID &p_vehicle) {
        load_add(p_vehicle, p_amount, static_cast<RailVehicleLoad::PlatformSide>(p_side));
    }

    void RailVehicleServer::_on_load_remove_command(const double p_amount, const int p_side, const RID &p_vehicle) {
        load_remove(p_vehicle, p_amount, static_cast<RailVehicleLoad::PlatformSide>(p_side));
    }

    void RailVehicleServer::vehicle_detach(const RID &p_vehicle) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        if (placement == nullptr) {
            return;
        }
        _disconnect_relays(p_vehicle, *placement);
        _disconnect_radio(p_vehicle, *placement);
        _leave_trainset(p_vehicle);
        const AxleFollower axles[AXLE_COUNT] = {placement->axles[AXLE_FRONT], placement->axles[AXLE_REAR]};
        const RID listed_track = placement->axles[placement->primary_axle].track;
        _track_changed(listed_track);
        vehicles.erase(p_vehicle);
        // Ours: the original never takes a removed vehicle's axles off its sections, which then
        // stay occupied - a vehicle detached here leaves its tracks as it would by driving off
        if (TrackServer *tracks = TrackServer::get_instance(); tracks != nullptr) {
            for (const AxleFollower &axle: axles) {
                tracks->track_axle_left(axle.track, p_vehicle);
            }
            tracks->track_report_vehicle_left(listed_track, p_vehicle);
        }
    }

    RID RailVehicleServer::trainset_create() {
        const RID trainset = UtilityFunctions::rid_from_int64(UtilityFunctions::rid_allocate_id());
        trainsets[trainset] = Trainset();
        return trainset;
    }

    /* A trainset that ended already - coupled into another, its vehicles gone - is freed by nothing;
     * the vehicles of one freed are each in a trainset of their own again */
    void RailVehicleServer::trainset_free(const RID &p_trainset) {
        Trainset *trainset = trainsets.getptr(p_trainset);
        if (trainset == nullptr) {
            return;
        }
        const Vector<RID> left = trainset->vehicles;
        for (const RID &vehicle: left) {
            vehicle_trainsets.erase(vehicle);
        }
        trainsets.erase(p_trainset);
        emit_signal(trainset_freed_signal, p_trainset);
        for (const RID &vehicle: left) {
            if (!vehicle_trainsets.has(vehicle)) {
                _regroup(vehicle);
            }
        }
    }

    void RailVehicleServer::trainset_set_name(const RID &p_trainset, const String &p_name) {
        Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL(trainset);
        trainset->name = p_name;
    }

    String RailVehicleServer::trainset_get_name(const RID &p_trainset) const {
        const Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL_V(trainset, String());
        return trainset->name;
    }

    void RailVehicleServer::trainset_set_description(const RID &p_trainset, const String &p_description) {
        Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL(trainset);
        trainset->description = p_description;
    }

    String RailVehicleServer::trainset_get_description(const RID &p_trainset) const {
        const Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL_V(trainset, String());
        return trainset->description;
    }

    void RailVehicleServer::trainset_set_player_drivable(const RID &p_trainset, const bool p_drivable) {
        Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL(trainset);
        trainset->player_drivable = p_drivable;
    }

    bool RailVehicleServer::trainset_is_player_drivable(const RID &p_trainset) const {
        const Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL_V(trainset, false);
        return trainset->player_drivable;
    }

    void RailVehicleServer::trainset_set_track(const RID &p_trainset, const RID &p_track, const double p_offset) {
        Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL(trainset);
        trainset->track = p_track;
        trainset->offset = p_offset;
    }

    void RailVehicleServer::trainset_clear(const RID &p_trainset) {
        Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL(trainset);
        trainset->members.clear();
    }

    void RailVehicleServer::trainset_add_vehicle(
            const RID &p_trainset, const RID &p_vehicle, const TrackServer::Direction p_direction, const double p_gap,
            const RailVehicleController::CouplingMode p_coupling_mode) {
        Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL(trainset);
        trainset->members.push_back({p_vehicle, p_direction, p_gap, p_coupling_mode});
    }

    TypedArray<RID> RailVehicleServer::trainset_get_vehicles(const RID &p_trainset) const {
        TypedArray<RID> result;
        const Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL_V(trainset, result);
        for (const RID &vehicle: trainset->vehicles) {
            result.push_back(vehicle);
        }
        return result;
    }

    double RailVehicleServer::trainset_get_mass(const RID &p_trainset) const {
        const Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL_V(trainset, 0.0);
        double mass = 0.0;
        for (const RID &vehicle: trainset->vehicles) {
            const VehiclePlacement *placement = vehicles.getptr(vehicle);
            const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
            if (controller != nullptr) {
                mass += controller->get_mass_total();
            }
        }
        return mass;
    }

    double RailVehicleServer::trainset_get_length(const RID &p_trainset) const {
        const Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL_V(trainset, 0.0);
        return trainset->length;
    }

    TypedArray<RID> RailVehicleServer::trainset_list() const {
        TypedArray<RID> result;
        for (const KeyValue<RID, Trainset> &trainset: trainsets) {
            result.push_back(trainset.key);
        }
        return result;
    }

    bool RailVehicleServer::vehicle_is_standing(const RID &p_vehicle) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        return controller == nullptr || controller->get_speed() <= STANDING_SPEED;
    }

    bool RailVehicleServer::vehicle_is_preparable(const RID &p_vehicle) const {
        const Ref<RailVehicleEnginePowerSource> power_source(
                vehicle_component_get(p_vehicle, RailVehicleComponentType::COMPONENT_ENGINE_POWER_SOURCE));
        return power_source.is_null() || power_source->is_power_available();
    }

    RID RailVehicleServer::vehicle_get_trainset(const RID &p_vehicle) const {
        const RID *trainset = vehicle_trainsets.getptr(p_vehicle);
        return trainset != nullptr ? *trainset : RID();
    }

    Vector<RID> RailVehicleServer::_coupled_vehicles(const RID &p_vehicle) const {
        const TypedArray<RID> coupled = vehicle_get_coupled(
                p_vehicle, RailVehicleController::COUPLER_END_FRONT, RailVehicleController::COUPLING_FLAG_COUPLER);
        Vector<RID> result;
        for (int index = 0; index < coupled.size(); ++index) {
            result.push_back(coupled[index]);
        }
        if (result.is_empty()) {
            result.push_back(p_vehicle);
        }
        return result;
    }

    int RailVehicleServer::_count_locomotives(const Vector<RID> &p_vehicles) const {
        int count = 0;
        for (const RID &vehicle: p_vehicles) {
            const VehiclePlacement *placement = vehicles.getptr(vehicle);
            const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
            if (controller != nullptr && controller->get_power() > POWERED_MIN) {
                ++count;
            }
        }
        return count;
    }

    int RailVehicleServer::_count_driven(const Vector<RID> &p_vehicles) const {
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL_V(vehicle_server, 0);
        int count = 0;
        for (const RID &vehicle: p_vehicles) {
            if (!vehicle_server->vehicle_list_persons(vehicle, VehiclePersonRole::VEHICLE_PERSON_ROLE_DRIVER)
                         .is_empty()) {
                ++count;
            }
        }
        return count;
    }

    bool
    RailVehicleServer::_stays(const Vector<RID> &p_part, const Vector<RID> &p_other, const bool p_part_in_front) const {
        const bool part_locomotive = _count_locomotives(p_part) > 0;
        if (part_locomotive != (_count_locomotives(p_other) > 0)) {
            return part_locomotive;
        }
        const bool part_driven = _count_driven(p_part) > 0;
        if (part_driven != (_count_driven(p_other) > 0)) {
            return part_driven;
        }
        if (p_part.size() != p_other.size()) {
            return p_part.size() > p_other.size();
        }
        return p_part_in_front;
    }

    RID RailVehicleServer::_make_trainset(const Vector<RID> &p_vehicles, const RIDMap<bool> &p_faced) {
        const RID trainset = UtilityFunctions::rid_from_int64(UtilityFunctions::rid_allocate_id());
        Trainset made;
        made.made_by_server = true;
        made.vehicles = p_vehicles;
        made.reversed = p_faced;
        trainsets[trainset] = made;
        for (const RID &vehicle: p_vehicles) {
            vehicle_trainsets[vehicle] = trainset;
        }
        _update_trainset(trainset);
        emit_signal(trainset_created_signal, trainset);
        emit_signal(trainset_vehicles_changed_signal, trainset);
        return trainset;
    }

    void RailVehicleServer::_set_trainset_vehicles(const RID &p_trainset, const Vector<RID> &p_vehicles) {
        Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL(trainset);
        trainset->vehicles = p_vehicles;
        for (const RID &vehicle: p_vehicles) {
            vehicle_trainsets[vehicle] = p_trainset;
        }
        _update_trainset(p_trainset);
        emit_signal(trainset_vehicles_changed_signal, p_trainset);
    }

    void RailVehicleServer::_leave_trainset(const RID &p_vehicle) {
        const RID *found = vehicle_trainsets.getptr(p_vehicle);
        if (found == nullptr) {
            return;
        }
        const RID trainset_rid = *found;
        vehicle_trainsets.erase(p_vehicle);
        Trainset *trainset = trainsets.getptr(trainset_rid);
        ERR_FAIL_NULL(trainset);
        trainset->vehicles.erase(p_vehicle);
        trainset->reversed.erase(p_vehicle);
        if (trainset->vehicles.is_empty() && trainset->made_by_server) {
            trainsets.erase(trainset_rid);
            emit_signal(trainset_freed_signal, trainset_rid);
            return;
        }
        _update_trainset(trainset_rid);
        emit_signal(trainset_vehicles_changed_signal, trainset_rid);
    }

    void RailVehicleServer::_regroup(const RID &p_vehicle) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        // a vehicle never stood on a track is in no trainset, coupled or not
        if (placing_trainset || placement == nullptr || !placement->axles[placement->primary_axle].track.is_valid()) {
            return;
        }
        const Vector<RID> coupled = _coupled_vehicles(p_vehicle);
        // the trainsets the coupled vehicles are in, in their order
        Vector<RID> involved;
        for (const RID &vehicle: coupled) {
            const RID *trainset = vehicle_trainsets.getptr(vehicle);
            if (trainset != nullptr && !involved.has(*trainset)) {
                involved.push_back(*trainset);
            }
        }
        if (involved.is_empty()) {
            _make_trainset(coupled, RIDMap<bool>());
            return;
        }
        if (involved.size() == 1) {
            const Vector<RID> before = trainsets[involved[0]].vehicles;
            // the same vehicles, whichever end each list starts from
            bool same = before.size() == coupled.size();
            for (int index = 0; same && index < coupled.size(); ++index) {
                same = before.has(coupled[index]);
            }
            if (same) {
                return;
            }
            // uncoupled: the coupled vehicles and the rest are two trainsets - the one that stays
            // keeps the RID, the other is a new one
            Vector<RID> rest;
            for (const RID &vehicle: before) {
                if (!coupled.has(vehicle)) {
                    rest.push_back(vehicle);
                }
            }
            if (rest.is_empty()) {
                _set_trainset_vehicles(involved[0], coupled); // only vehicles added
                return;
            }
            const bool in_front = coupled.has(before[0]);
            const bool coupled_stay = _stays(coupled, rest, in_front);
            // the part split off faces the way the whole did
            RIDMap<bool> faced;
            faced = trainsets[involved[0]].reversed;
            _set_trainset_vehicles(involved[0], coupled_stay ? coupled : rest);
            const RID split = _make_trainset(coupled_stay ? rest : coupled, faced);
            // what the scenario offers the player it offers of either part
            trainsets[split].player_drivable = trainsets[involved[0]].player_drivable;
            emit_signal(trainset_split_signal, involved[0], split);
            return;
        }
        // coupled: the trainsets join in the one that stays, the others end
        RID staying = involved[0];
        for (int index = 1; index < involved.size(); ++index) {
            const Vector<RID> &candidate = trainsets[involved[index]].vehicles;
            const Vector<RID> &current = trainsets[staying].vehicles;
            const bool in_front = coupled.find(candidate[0]) < coupled.find(current[0]);
            if (_stays(candidate, current, in_front)) {
                staying = involved[index];
            }
        }
        for (const RID &absorbed: involved) {
            if (absorbed == staying) {
                continue;
            }
            for (const RID &vehicle: coupled) {
                if (vehicle_trainsets.has(vehicle) && vehicle_trainsets[vehicle] == absorbed) {
                    vehicle_trainsets[vehicle] = staying;
                }
            }
            Trainset &ending = trainsets[absorbed];
            Vector<RID> kept;
            for (const RID &vehicle: ending.vehicles) {
                if (!coupled.has(vehicle)) {
                    kept.push_back(vehicle);
                }
            }
            emit_signal(trainset_merged_signal, staying, absorbed);
            if (kept.is_empty() && ending.made_by_server) {
                trainsets.erase(absorbed);
                emit_signal(trainset_freed_signal, absorbed);
            } else {
                ending.vehicles = kept;
                _update_trainset(absorbed);
                emit_signal(trainset_vehicles_changed_signal, absorbed);
            }
        }
        _set_trainset_vehicles(staying, coupled);
    }

    void RailVehicleServer::trainset_place(const RID &p_trainset) {
        Trainset *trainset = trainsets.getptr(p_trainset);
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        const TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL(trainset);
        ERR_FAIL_NULL(vehicle_server);
        ERR_FAIL_NULL(tracks);
        trainset->placement_pending = true;
        if (!tracks->track_exists(trainset->track)) {
            return;
        }
        for (const TrainsetMember &member: trainset->members) {
            if (!vehicles.has(member.vehicle) || !vehicle_server->vehicle_is_simulation_ready(member.vehicle)) {
                return;
            }
        }
        trainset->placement_pending = false;
        // standing anew it faces the scenery's way, not the one it had
        trainset->reversed.clear();
        for (const TrainsetMember &member: trainset->members) {
            trainset->reversed.insert(member.vehicle, member.direction == TrackServer::DIRECTION_REVERSED);
        }
        const Vector<TrainsetMember> members = trainset->members;
        const RID placed_track = trainset->track;
        const double placed_offset = trainset->offset;
        // its vehicles leave the trainsets they were in, and are this one's once all stand coupled
        placing_trainset = true;
        for (const TrainsetMember &member: members) {
            _leave_trainset(member.vehicle);
        }
        // standing anew in another order, the vehicles let go of each other first - coupled again
        // pair by pair, the old pairs would close the trainset into a ring
        RIDSet member_vehicles;
        for (const TrainsetMember &member: members) {
            member_vehicles.insert(member.vehicle);
        }
        for (const TrainsetMember &member: members) {
            RailVehicleController *controller = _get_controller(*vehicles.getptr(member.vehicle));
            for (const RailVehicleController::CouplerEnd end:
                 {RailVehicleController::COUPLER_END_FRONT, RailVehicleController::COUPLER_END_REAR}) {
                const Ref<RailVehicleController> other = controller->is_coupled(end)
                                                                 ? controller->get_coupled_controller(end)
                                                                 : Ref<RailVehicleController>();
                if (other.is_valid() && member_vehicles.has(other->get_rid())) {
                    controller->uncouple(end);
                }
            }
        }
        // the front of each at the trainset's offset less its gap - none standing reversed - its
        // centre half its length back (DynObj.cpp:2308), the next one behind it
        // (simulationstateserializer.cpp:1066-1076)
        // AttachNext: the front vehicle's end is its rear, the next vehicle's end its front - each
        // the other way round standing reversed (iDirection, DynObj.cpp:1807, 2590); of a pair with
        // one automatic coupler the other end takes the automatic one's adapter, which stands
        // between them (DynObj.cpp:2740-2765)
        const auto ahead_end = [](const TrainsetMember &p_member) {
            return p_member.direction == TrackServer::DIRECTION_REVERSED ? RailVehicleController::COUPLER_END_FRONT
                                                                         : RailVehicleController::COUPLER_END_REAR;
        };
        const auto behind_end = [](const TrainsetMember &p_member) {
            return p_member.direction == TrackServer::DIRECTION_REVERSED ? RailVehicleController::COUPLER_END_REAR
                                                                         : RailVehicleController::COUPLER_END_FRONT;
        };
        Vector<double> adapter_lengths;
        adapter_lengths.resize(members.size());
        adapter_lengths.fill(0.0);
        Vector<bool> adapted;
        adapted.resize(members.size());
        adapted.fill(false);
        for (int index = 1; index < members.size(); ++index) {
            const RailVehicleController *ahead = _get_controller(*vehicles.getptr(members[index - 1].vehicle));
            const RailVehicleController *behind = _get_controller(*vehicles.getptr(members[index].vehicle));
            const bool ahead_automatic = ahead->is_coupler_automatic(ahead_end(members[index - 1]));
            if (ahead_automatic != behind->is_coupler_automatic(behind_end(members[index]))) {
                adapted.set(index, true);
                adapter_lengths.set(
                        index,
                        ahead_automatic ? ahead->get_coupler_adapter_length() : behind->get_coupler_adapter_length());
            }
        }
        double front = placed_offset;
        for (int index = 0; index < members.size(); ++index) {
            const TrainsetMember &member = members[index];
            const double gap = member.direction == TrackServer::DIRECTION_REVERSED ? 0.0 : member.gap;
            const double length = _get_controller(*vehicles.getptr(member.vehicle))->get_dimensions_length();
            front -= adapter_lengths[index];
            vehicle_set_track(member.vehicle, placed_track, front - gap - (0.5 * length), member.direction);
            front -= gap + length;
        }
        // what the couplers of a pair allow is known of the neighbour found beyond the end
        for (const TrainsetMember &member: members) {
            vehicle_update_neighbours(member.vehicle);
        }
        for (int index = 1; index < members.size(); ++index) {
            const TrainsetMember &ahead = members[index - 1];
            const TrainsetMember &behind = members[index];
            coupler_attach(
                    ahead.vehicle, ahead_end(ahead), behind.vehicle, behind_end(behind),
                    RailVehicleController::coupling_mode_get_flags(
                            ahead.coupling_mode, coupler_get_joinable_flags(ahead.vehicle, ahead_end(ahead))));
            if (adapted[index]) {
                RailVehicleController *ahead_controller = _get_controller(*vehicles.getptr(ahead.vehicle));
                if (ahead_controller->is_coupler_automatic(ahead_end(ahead))) {
                    _get_controller(*vehicles.getptr(behind.vehicle))->coupler_adapter_fit(behind_end(behind));
                } else {
                    ahead_controller->coupler_adapter_fit(ahead_end(ahead));
                }
            }
        }
        placing_trainset = false;
        Vector<RID> placed;
        for (const TrainsetMember &member: members) {
            placed.push_back(member.vehicle);
        }
        _set_trainset_vehicles(p_trainset, placed);
        // those it does not couple to the next - a `dynamic` of no coupling - are trainsets of their own
        for (const RID &vehicle: placed) {
            _regroup(vehicle);
        }
    }

    /* A trainset asked to stand before all its vehicles had their simulation stands now */
    void RailVehicleServer::_on_project_settings_changed() {
        diagnostics = ProjectSettings::get_singleton()->get_setting(DIAGNOSTICS_SETTING);
    }

    void RailVehicleServer::_on_vehicle_configured(const RID &p_vehicle) {
        if (VehiclePlacement *placement = vehicles.getptr(p_vehicle); placement != nullptr) {
            _connect_radio(p_vehicle, *placement);
        }
        Vector<RID> pending;
        for (const KeyValue<RID, Trainset> &trainset: trainsets) {
            if (!trainset.value.placement_pending) {
                continue;
            }
            for (const TrainsetMember &member: trainset.value.members) {
                if (member.vehicle == p_vehicle) {
                    pending.push_back(trainset.key);
                    break;
                }
            }
        }
        for (const RID &trainset: pending) {
            trainset_place(trainset);
        }
        // with its simulation the vehicle's brakes and cabs are known; a trainset just placed
        // was worked out as it stood
        if (const RID trainset = vehicle_get_trainset(p_vehicle); trainset.is_valid() && !pending.has(trainset)) {
            _update_trainset(trainset);
        }
    }

    Ref<RailVehicleRadio> RailVehicleServer::_get_radio(const VehiclePlacement &p_placement) const {
        return Ref<RailVehicleRadio>(
                Object::cast_to<RailVehicleRadio>(ObjectDB::get_instance(p_placement.radio_component_id)));
    }

    void RailVehicleServer::_connect_radio(const RID &p_vehicle, VehiclePlacement &p_placement) {
        const RailVehicleController *controller = _get_controller(p_placement);
        const Ref<RailVehicleRadio> radio = controller != nullptr
                                                    ? controller->get_component(VehicleComponentType::COMPONENT_RADIO)
                                                    : Ref<VehicleComponent>();
        if (radio.is_null() || ObjectID(radio->get_instance_id()) == p_placement.radio_component_id) {
            return;
        }
        _disconnect_radio(p_vehicle, p_placement);
        p_placement.radio_component_id = ObjectID(radio->get_instance_id());
        radio->connect(
                RailVehicleRadio::radio_stop_sent_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_radio_stop_sent).bind(p_vehicle));
        radio->connect(
                RailVehicleRadio::radio_call_sent_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_radio_call_sent).bind(p_vehicle));
        // a radio of the ether for as long as the vehicle has it, powered or not: one switched on
        // mid-message hears the rest of it, as the original's cab plays every message muted until
        // the radio is on (TTrain::radio_message(), Train.cpp:11010-11029) - the component sends
        // only when powered, and the cab plays only what a powered radio tuned to it hears
        if (RadioServer *radios = RadioServer::get_instance(); radios != nullptr) {
            p_placement.radio = radios->radio_create();
            radios->radio_set_vehicle(p_placement.radio, p_vehicle);
            radios->radio_set_receive_callback(
                    p_placement.radio,
                    callable_mp(this, &RailVehicleServer::_on_vehicle_radio_received).bind(p_vehicle));
        }
    }

    void RailVehicleServer::_disconnect_radio(const RID &p_vehicle, VehiclePlacement &p_placement) {
        if (RadioServer *radios = RadioServer::get_instance(); radios != nullptr && p_placement.radio.is_valid()) {
            radios->radio_free(p_placement.radio);
        }
        p_placement.radio = RID();
        if (const Ref<RailVehicleRadio> radio = _get_radio(p_placement); radio.is_valid()) {
            radio->disconnect(
                    RailVehicleRadio::radio_stop_sent_signal,
                    callable_mp(this, &RailVehicleServer::_on_vehicle_radio_stop_sent).bind(p_vehicle));
            radio->disconnect(
                    RailVehicleRadio::radio_call_sent_signal,
                    callable_mp(this, &RailVehicleServer::_on_vehicle_radio_call_sent).bind(p_vehicle));
        }
        p_placement.radio_component_id = ObjectID();
    }

    // Radio-Stop reaches every vehicle within reach, the sender itself included
    // (basic_region::RadioStop, scene.cpp:1269) - the ether keeps a radio from hearing itself, so the
    // sender is handed its own
    void RailVehicleServer::_on_vehicle_radio_stop_sent(const RID &p_vehicle) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        RadioServer *radios = RadioServer::get_instance();
        if (placement == nullptr || radios == nullptr || !placement->radio.is_valid()) {
            return;
        }
        radios->radio_transmit(
                placement->radio, RadioServer::CHANNEL_ALL, RadioServer::RADIO_STOP_REACH,
                RadioServer::KIND_RADIO_STOP);
        _on_vehicle_radio_received(
                RadioServer::KIND_RADIO_STOP, RadioServer::CHANNEL_ALL, Variant(), Vector3(), p_vehicle);
    }

    // A call goes out on the radio's channel, as far as anybody listens (Event.cpp:2255-2268)
    void RailVehicleServer::_on_vehicle_radio_call_sent(const int64_t p_call, const RID &p_vehicle) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        RadioServer *radios = RadioServer::get_instance();
        const Ref<RailVehicleRadio> radio = placement != nullptr ? _get_radio(*placement) : Ref<RailVehicleRadio>();
        if (radios == nullptr || radio.is_null() || !placement->radio.is_valid()) {
            return;
        }
        radios->radio_transmit(placement->radio, radio->get_channel(), 0.0, RadioServer::KIND_CALL, p_call);
    }

    // What the vehicle's radio heard is handed down to it, with whether somebody drives the vehicle
    void RailVehicleServer::_on_vehicle_radio_received(
            const int64_t p_kind, const int64_t p_channel, const Variant &p_payload, const Vector3 & /* p_position */,
            const RID &p_vehicle) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        const Ref<RailVehicleRadio> radio = placement != nullptr ? _get_radio(*placement) : Ref<RailVehicleRadio>();
        if (vehicle_server == nullptr || radio.is_null()) {
            return;
        }
        const bool driven =
                vehicle_server->vehicle_has_person_role(p_vehicle, VehiclePersonRole::VEHICLE_PERSON_ROLE_DRIVER);
        if (radio->radio_receive(
                    static_cast<RadioServer::Kind>(p_kind), static_cast<int>(p_channel), p_payload, driven) &&
            p_kind == RadioServer::KIND_RADIO_STOP) {
            emit_signal(vehicle_emergency_signal_received_signal, p_vehicle);
        }
    }

    void RailVehicleServer::vehicle_send_line_command(
            const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end,
            const BitField<RailVehicleController::CouplingFlags> p_flags, const StringName &p_command,
            const Variant &p_p1, const Variant &p_p2) {
        ERR_FAIL_COND_MSG(static_cast<int64_t>(p_flags) == 0, "No coupling to send along.");
        VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL(vehicle_server);
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        RailVehicleController *vehicle = placement != nullptr ? _get_controller(*placement) : nullptr;
        // the vehicles along the line with the end it enters each by, all found before any takes the
        // command: a command may change the couplings
        Vector<RID> receivers;
        Vector<RailVehicleController::CouplerEnd> entered_ends;
        RailVehicleController::CouplerEnd end = p_end;
        while (vehicle != nullptr && vehicle->is_coupled_by(end, p_flags)) {
            const RailVehicleController::CouplerEnd entered = vehicle->get_coupled_end(end);
            vehicle = vehicle->get_coupled_controller(end).ptr();
            // a vehicle that carries no such command passes it on, untaken
            if (vehicle->get_commands().has(p_command)) {
                receivers.push_back(vehicle->get_rid());
                entered_ends.push_back(entered);
            }
            end = RailVehicleController::opposite_end(entered);
        }
        for (int index = 0; index < receivers.size(); ++index) {
            emit_signal(
                    vehicle_line_command_received_signal, receivers[index], p_vehicle, entered_ends[index], p_command);
            vehicle_server->vehicle_send_command(receivers[index], p_command, p_p1, p_p2);
        }
    }

    TypedArray<RID> RailVehicleServer::vehicle_get_coupled(
            const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end,
            const BitField<RailVehicleController::CouplingFlags> p_flags) const {
        TypedArray<RID> result;
        // no flag at all joins every end, coupled or not
        ERR_FAIL_COND_V_MSG(static_cast<int64_t>(p_flags) == 0, result, "No coupling to follow.");
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        RailVehicleController *first = placement != nullptr ? _get_controller(*placement) : nullptr;
        if (first == nullptr) {
            return result;
        }
        // out through p_end to the last vehicle; entering a neighbour by one end, the walk leaves it
        // by the other, whichever way round it stands
        RailVehicleController::CouplerEnd end = p_end;
        while (first->is_coupled_by(end, p_flags)) {
            const RailVehicleController::CouplerEnd entered = first->get_coupled_end(end);
            first = first->get_coupled_controller(end).ptr();
            end = RailVehicleController::opposite_end(entered);
        }
        // and back, from that end, through every vehicle joined the same way
        RailVehicleController *vehicle = first;
        end = RailVehicleController::opposite_end(end);
        while (vehicle != nullptr) {
            result.push_back(vehicle->get_rid());
            if (!vehicle->is_coupled_by(end, p_flags)) {
                break;
            }
            const RailVehicleController::CouplerEnd entered = vehicle->get_coupled_end(end);
            vehicle = vehicle->get_coupled_controller(end).ptr();
            end = RailVehicleController::opposite_end(entered);
        }
        return result;
    }

    /* TDynamicObject::find_vehicle() (DynObj.h:886-903): this vehicle, then those joined towards its
     * rear, then towards its front - the first that satisfies p_predicate */
    template<typename Predicate>
    static RailVehicleController *find_joined(
            RailVehicleController *p_first, const BitField<RailVehicleController::CouplingFlags> p_flags,
            Predicate p_predicate) {
        if (p_predicate(p_first)) {
            return p_first;
        }
        for (const RailVehicleController::CouplerEnd start:
             {RailVehicleController::COUPLER_END_REAR, RailVehicleController::COUPLER_END_FRONT}) {
            RailVehicleController *vehicle = p_first;
            RailVehicleController::CouplerEnd end = start;
            while (vehicle->is_coupled_by(end, p_flags)) {
                const RailVehicleController::CouplerEnd entered = vehicle->get_coupled_end(end);
                vehicle = vehicle->get_coupled_controller(end).ptr();
                end = RailVehicleController::opposite_end(entered);
                if (p_predicate(vehicle)) {
                    return vehicle;
                }
            }
        }
        return nullptr;
    }

    RID RailVehicleServer::vehicle_find_powered(const RID &p_vehicle) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        RailVehicleController *first = placement != nullptr ? _get_controller(*placement) : nullptr;
        if (first == nullptr) {
            return RID();
        }
        const RailVehicleController *powered =
                find_joined(first, first->get_unit_coupling(), [](const RailVehicleController *p_vehicle) {
                    return p_vehicle->get_power() > POWERED_MIN;
                });
        return powered != nullptr ? powered->get_rid() : p_vehicle;
    }

    RID RailVehicleServer::vehicle_find_pantograph_carrier(const RID &p_vehicle) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        RailVehicleController *first = placement != nullptr ? _get_controller(*placement) : nullptr;
        if (first == nullptr) {
            return RID();
        }
        const auto carries = [](const RailVehicleController *p_vehicle) {
            const Ref<RailVehicleEnginePowerSource> source =
                    p_vehicle->get_rail_component(RailVehicleComponentType::COMPONENT_ENGINE_POWER_SOURCE);
            return source.is_valid() &&
                   source->get_source_type() == RailVehicleController::POWER_SOURCE_CURRENTCOLLECTOR &&
                   source->get_current_collector_number_of_collectors() > 0;
        };
        for (const RailVehicleController::CouplingFlags flag:
             {RailVehicleController::COUPLING_FLAG_PERMANENT, RailVehicleController::COUPLING_FLAG_CONTROL}) {
            if (const RailVehicleController *carrier = find_joined(first, flag, carries); carrier != nullptr) {
                return carrier->get_rid();
            }
        }
        return RID();
    }

    void RailVehicleServer::vehicle_wake(const RID &p_vehicle) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        RailVehicleController *controller = _get_controller(*placement);
        ERR_FAIL_NULL(controller);
        controller->wake();
    }

    Ref<VehicleComponent>
    RailVehicleServer::vehicle_component_get(const RID &p_vehicle, const RailVehicleComponentType::Type p_type) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        return controller != nullptr ? controller->get_rail_component(p_type) : Ref<VehicleComponent>();
    }

    String RailVehicleServer::coupler_get_adapter_model(
            const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        return controller != nullptr ? controller->get_coupler_adapter_fitted_model(p_end) : String();
    }

    Vector3
    RailVehicleServer::coupler_get_position(const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL_V(controller, Vector3());
        ERR_FAIL_NULL_V(vehicle_server, Vector3());
        const Transform3D transform = vehicle_server->vehicle_get_transform(p_vehicle);
        // vehicles face -Z; the front coupler is half the length ahead of the centre
        const Vector3 half_length = transform.basis.get_column(2).normalized() *
                                    static_cast<real_t>(0.5 * controller->get_dimensions_length());
        return p_end == RailVehicleController::COUPLER_END_FRONT ? transform.origin - half_length
                                                                 : transform.origin + half_length;
    }

    RailVehicleController::CouplerEnd
    RailVehicleServer::coupler_get_nearest(const RID &p_vehicle, const Vector3 &p_position) const {
        return p_position.distance_squared_to(
                       coupler_get_position(p_vehicle, RailVehicleController::COUPLER_END_FRONT)) <=
                               p_position.distance_squared_to(
                                       coupler_get_position(p_vehicle, RailVehicleController::COUPLER_END_REAR))
                       ? RailVehicleController::COUPLER_END_FRONT
                       : RailVehicleController::COUPLER_END_REAR;
    }

    bool
    RailVehicleServer::coupler_is_automatic(const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        return controller != nullptr && controller->is_coupler_automatic(p_end);
    }

    BitField<RailVehicleController::CouplingFlags> RailVehicleServer::coupler_get_joinable_flags(
            const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        return controller != nullptr ? controller->get_coupler_joinable_flags(p_end)
                                     : RailVehicleController::COUPLING_FLAG_NONE;
    }

    double RailVehicleServer::coupler_get_adapter_length(
            const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        return controller != nullptr ? controller->get_coupler_adapter_fitted_length(p_end) : 0.0;
    }

    double RailVehicleServer::coupler_get_adapter_height(
            const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        return controller != nullptr ? controller->get_coupler_adapter_fitted_height(p_end) : 0.0;
    }

    void RailVehicleServer::coupler_attach(
            const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end, const RID &p_other,
            const RailVehicleController::CouplerEnd p_other_end,
            const BitField<RailVehicleController::CouplingFlags> p_coupling) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const VehiclePlacement *other = vehicles.getptr(p_other);
        ERR_FAIL_COND(placement == nullptr || other == nullptr);
        RailVehicleController *controller = _get_controller(*placement);
        RailVehicleController *other_controller = _get_controller(*other);
        ERR_FAIL_COND(controller == nullptr || other_controller == nullptr);
        controller->couple(Ref<RailVehicleController>(other_controller), p_end, p_other_end, p_coupling);
    }

    void RailVehicleServer::coupler_connect(const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        ERR_FAIL_NULL(controller);
        controller->coupler_connect(p_end);
    }

    void RailVehicleServer::coupler_disconnect(const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        ERR_FAIL_NULL(controller);
        controller->coupler_disconnect(p_end);
    }

    bool
    RailVehicleServer::coupler_adapter_attach(const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        ERR_FAIL_NULL_V(controller, false);
        return controller->coupler_adapter_attach(p_end);
    }

    bool
    RailVehicleServer::coupler_adapter_remove(const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        ERR_FAIL_NULL_V(controller, false);
        return controller->coupler_adapter_remove(p_end);
    }

    void RailVehicleServer::_on_coupler_connect_command(const int64_t p_end, const RID &p_vehicle) {
        coupler_connect(p_vehicle, static_cast<RailVehicleController::CouplerEnd>(p_end));
    }

    void RailVehicleServer::_on_coupler_disconnect_command(const int64_t p_end, const RID &p_vehicle) {
        coupler_disconnect(p_vehicle, static_cast<RailVehicleController::CouplerEnd>(p_end));
    }

    bool RailVehicleServer::_on_coupler_adapter_attach_command(const int64_t p_end, const RID &p_vehicle) {
        return coupler_adapter_attach(p_vehicle, static_cast<RailVehicleController::CouplerEnd>(p_end));
    }

    bool RailVehicleServer::_on_coupler_adapter_remove_command(const int64_t p_end, const RID &p_vehicle) {
        return coupler_adapter_remove(p_vehicle, static_cast<RailVehicleController::CouplerEnd>(p_end));
    }

    void RailVehicleServer::_on_vehicle_controller_changed(const RID &p_vehicle) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        if (placement == nullptr || vehicle_server == nullptr) {
            return;
        }
        _disconnect_relays(p_vehicle, *placement);
        _disconnect_radio(p_vehicle, *placement);
        placement->controller = vehicle_server->vehicle_get_controller(p_vehicle);
        // the scans that found it hold the previous controller
        _track_changed(placement->axles[placement->primary_axle].track);
        _connect_relays(p_vehicle, *placement);
        // the axle distance is the new controller's
        _place_axles(p_vehicle, _vehicle_centre(*placement));
        placement = vehicles.getptr(p_vehicle); // the track signals may have rehashed
        // a newly bound controller takes the rail values before its simulation starts
        // (VehicleServer::vehicle_bind_controller() tells this before starting it)
        if (RailVehicleController *controller = _get_controller(*placement); controller != nullptr) {
            controller->set_type_name(placement->type_name);
            controller->set_load_name(placement->load_name);
            controller->set_load_amount(placement->load_amount);
            controller->emit_position_changed_if_needed();
        }
        _hand_driver_cabin_kind(p_vehicle);
    }

    /* The axle distance comes from the wheels' configuration and the vehicle's length, and the
     * body hangs between the axles */
    void RailVehicleServer::_on_vehicle_config_changed(const RID &p_vehicle) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        if (placement == nullptr) {
            return;
        }
        _place_axles(p_vehicle, _vehicle_centre(*placement));
        if (const RID trainset = vehicle_get_trainset(p_vehicle); trainset.is_valid()) {
            _update_trainset(trainset);
        }
        placement = vehicles.getptr(p_vehicle); // the track signals may have rehashed
        /* The pantographs rebuilt with their new geometry (RailVehiclePantographs) keep their height,
         * but a raised one is held under the wire over it - from there the arms press on as before */
        const RailVehicleController *controller = _get_controller(*placement);
        if (controller == nullptr || !placement->axles[placement->primary_axle].track.is_valid()) {
            return;
        }
        const Ref<RailVehicleEnginePowerSource> power_source =
                controller->get_rail_component(RailVehicleComponentType::COMPONENT_ENGINE_POWER_SOURCE);
        const Ref<RailVehiclePantographs> pantographs =
                controller->get_rail_component(RailVehicleComponentType::COMPONENT_PANTOGRAPHS);
        if (power_source.is_null() || pantographs.is_null()) {
            return;
        }
        const bool active[2] = {
                power_source->get_collector_pantograph_first_active(),
                power_source->get_collector_pantograph_second_active()};
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL(vehicle_server);
        const Transform3D frame = vehicle_server->vehicle_get_transform(p_vehicle);
        const double half_width = 0.5 * power_source->get_current_collector_sliding_width();
        const int count = pantographs->get_pantograph_count();
        placement->pantographs.resize(count);
        for (int pantograph = 0; pantograph < count; ++pantograph) {
            if (!pantographs->get_pantograph_has_geometry(pantograph) ||
                !active[pantographs->get_pantograph_control(pantograph)]) {
                continue;
            }
            const double wire_height = _find_pantograph_wire(
                    p_vehicle, placement->pantographs[pantograph], pantograph,
                    pantographs->get_pantograph_position(pantograph), frame, half_width)["height"];
            pantographs->pantograph_fit(pantograph, wire_height);
        }
    }

    void RailVehicleServer::_connect_relays(const RID &p_vehicle, const VehiclePlacement &p_placement) {
        RailVehicleController *controller = _get_controller(p_placement);
        if (controller == nullptr) {
            return;
        }
        controller->connect(
                RailVehicleController::trainset_changed_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_trainset_changed).bind(p_vehicle));
        controller->connect(
                RailVehicleController::derailed_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_derailed).bind(p_vehicle));
        controller->connect(
                RailVehicleController::coupler_attached_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_coupler_attached).bind(p_vehicle));
        controller->connect(
                RailVehicleController::coupler_detached_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_coupler_detached).bind(p_vehicle));
        controller->connect(
                RailVehicleController::coupler_adapter_attached_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_coupler_adapter_attached).bind(p_vehicle));
        controller->connect(
                RailVehicleController::coupler_adapter_removed_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_coupler_adapter_removed).bind(p_vehicle));
        controller->connect(
                RailVehicleController::active_cabin_changed_signal,
                callable_mp(this, &RailVehicleServer::_trainset_follow_command).bind(p_vehicle));
        // the vehicle's load and coupler commands are the server's operations under its handle
        controller->register_command(
                "load_add", callable_mp(this, &RailVehicleServer::_on_load_add_command).bind(p_vehicle));
        controller->register_command(
                "load_remove", callable_mp(this, &RailVehicleServer::_on_load_remove_command).bind(p_vehicle));
        controller->register_command(
                "coupler_connect", callable_mp(this, &RailVehicleServer::_on_coupler_connect_command).bind(p_vehicle));
        controller->register_command(
                "coupler_disconnect",
                callable_mp(this, &RailVehicleServer::_on_coupler_disconnect_command).bind(p_vehicle));
        controller->register_command(
                "coupler_adapter_attach",
                callable_mp(this, &RailVehicleServer::_on_coupler_adapter_attach_command).bind(p_vehicle));
        controller->register_command(
                "coupler_adapter_remove",
                callable_mp(this, &RailVehicleServer::_on_coupler_adapter_remove_command).bind(p_vehicle));
    }

    void RailVehicleServer::_disconnect_relays(const RID &p_vehicle, const VehiclePlacement &p_placement) {
        RailVehicleController *controller = _get_controller(p_placement);
        if (controller == nullptr) {
            return;
        }
        controller->disconnect(
                RailVehicleController::trainset_changed_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_trainset_changed).bind(p_vehicle));
        controller->disconnect(
                RailVehicleController::derailed_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_derailed).bind(p_vehicle));
        controller->disconnect(
                RailVehicleController::coupler_attached_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_coupler_attached).bind(p_vehicle));
        controller->disconnect(
                RailVehicleController::coupler_detached_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_coupler_detached).bind(p_vehicle));
        controller->disconnect(
                RailVehicleController::coupler_adapter_attached_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_coupler_adapter_attached).bind(p_vehicle));
        controller->disconnect(
                RailVehicleController::coupler_adapter_removed_signal,
                callable_mp(this, &RailVehicleServer::_on_vehicle_coupler_adapter_removed).bind(p_vehicle));
        controller->disconnect(
                RailVehicleController::active_cabin_changed_signal,
                callable_mp(this, &RailVehicleServer::_trainset_follow_command).bind(p_vehicle));
        controller->unregister_command("load_add");
        controller->unregister_command("load_remove");
        controller->unregister_command("coupler_connect");
        controller->unregister_command("coupler_disconnect");
        controller->unregister_command("coupler_adapter_attach");
        controller->unregister_command("coupler_adapter_remove");
    }

    void RailVehicleServer::_on_cabin_person_entered(
            const RID &p_cabin, const RID & /* p_person */, VehiclePersonRole::Role /* p_role */) {
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL(vehicle_server);
        _update_driver_cabin(vehicle_server->cabin_get_vehicle(p_cabin));
    }

    void RailVehicleServer::_on_cabin_person_left(const RID &p_cabin, const RID & /* p_person */) {
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL(vehicle_server);
        _update_driver_cabin(vehicle_server->cabin_get_vehicle(p_cabin));
    }

    void RailVehicleServer::_on_cabin_person_role_changed(
            const RID &p_cabin, const RID & /* p_person */, VehiclePersonRole::Role /* p_role */) {
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL(vehicle_server);
        _update_driver_cabin(vehicle_server->cabin_get_vehicle(p_cabin));
    }

    void
    RailVehicleServer::_on_cabin_person_moved(const RID &p_cabin, const RID & /* p_person */, const RID &p_previous) {
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL(vehicle_server);
        const RID vehicle = vehicle_server->cabin_get_vehicle(p_cabin);
        const RID previous_vehicle = vehicle_server->cabin_get_vehicle(p_previous);
        _update_driver_cabin(vehicle);
        if (previous_vehicle != vehicle) {
            _update_driver_cabin(previous_vehicle);
        }
    }

    /* A cabin taken off the vehicle is no cabin of its kind any more */
    void RailVehicleServer::_on_vehicle_cabin_detached(const RID &p_vehicle, const RID &p_cabin) {
        if (VehiclePlacement *placement = vehicles.getptr(p_vehicle); placement != nullptr) {
            placement->cabin_kinds.erase(p_cabin);
        }
    }

    /* A vehicle left standing has switched its simulation off, and whoever sits down to drive it
     * wakes it */
    void RailVehicleServer::_update_driver_cabin(const RID &p_vehicle) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        if (placement == nullptr) {
            return;
        }
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL(vehicle_server);
        placement->driver = _find_driver(p_vehicle);
        const RID cabin = placement->driver.is_valid() ? vehicle_server->person_get_cabin(placement->driver) : RID();
        if (placement->driver_cabin == cabin) {
            return;
        }
        placement->driver_cabin = cabin;
        _hand_driver_cabin_kind(p_vehicle);
        if (RailVehicleController *controller = _get_controller(*placement);
            controller != nullptr && cabin.is_valid()) {
            controller->wake();
        }
        emit_signal(vehicle_driver_cabin_changed_signal, p_vehicle, cabin);
        _trainset_follow_command(p_vehicle);
    }

    /* The controller holds what its occupied cab is (CabOccupied), and only this server tells it -
     * again to every controller the vehicle gets */
    void RailVehicleServer::_hand_driver_cabin_kind(const RID &p_vehicle) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        if (controller != nullptr) {
            controller->set_driver_cabin_kind(cabin_get_kind(placement->driver_cabin));
        }
    }

    void RailVehicleServer::_on_vehicle_trainset_changed(const RID &p_vehicle) {
        _regroup(p_vehicle);
    }

    void RailVehicleServer::_on_vehicle_derailed(const int64_t p_cause, const RID &p_vehicle) {
        emit_signal(vehicle_derailed_signal, p_vehicle, p_cause);
    }

    void RailVehicleServer::_on_vehicle_coupler_attached(const int64_t p_flag, const RID &p_vehicle) {
        emit_signal(coupler_attached_signal, p_vehicle, p_flag);
    }

    void RailVehicleServer::_on_vehicle_coupler_detached(const int64_t p_flag, const RID &p_vehicle) {
        emit_signal(coupler_detached_signal, p_vehicle, p_flag);
    }

    void RailVehicleServer::_on_vehicle_coupler_adapter_attached(const int64_t p_end, const RID &p_vehicle) {
        emit_signal(coupler_adapter_attached_signal, p_vehicle, p_end);
    }

    void RailVehicleServer::_on_vehicle_coupler_adapter_removed(const int64_t p_end, const RID &p_vehicle) {
        emit_signal(coupler_adapter_removed_signal, p_vehicle, p_end);
    }

    TypedArray<RID> RailVehicleServer::vehicle_get_rids_in_rect(const Rect2 &p_rect) const {
        TypedArray<RID> result;
        const TrackServer *tracks = TrackServer::get_instance();
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL_V(tracks, result);
        ERR_FAIL_NULL_V(vehicle_server, result);
        for (const KeyValue<RID, VehiclePlacement> &entry: vehicles) {
            // a vehicle not standing on a track has no place on the map
            if (!tracks->track_exists(entry.value.axles[entry.value.primary_axle].track)) {
                continue;
            }
            const Vector3 position = vehicle_server->vehicle_get_position(entry.key);
            if (p_rect.has_point(Vector2(position.x, position.z))) {
                result.push_back(entry.key);
            }
        }
        return result;
    }

    void RailVehicleServer::vehicle_set_track(
            const RID &p_vehicle, const RID &p_track, const double p_track_offset,
            const TrackServer::Direction p_track_direction) {
        if (!vehicles.has(p_vehicle)) {
            return;
        }
        TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL(tracks);
        AxleFollower centre;
        centre.track = p_track;
        centre.track_direction = p_track_direction;
        centre.track_is_switch = tracks->track_is_switch(p_track);
        centre.switch_track = centre.track_is_switch
                                      ? tracks->switch_get_active_track(tracks->track_get_switch(p_track))
                                      : TrackServer::TRACK_COMMON;
        centre.track_offset = CLAMP(p_track_offset, 0.0, tracks->track_get_length(p_track, centre.switch_track));
        const double remaining_offset = p_track_offset - centre.track_offset;
        const double direction_sign = p_track_direction == TrackServer::DIRECTION_NORMAL ? -1.0 : 1.0;
        _walk_axle(centre, remaining_offset * direction_sign, false, nullptr);
        _place_axles(p_vehicle, centre);
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement); // a listener of the track signals freed it
        placement->placement_unreported = false;
        if (!vehicle_trainsets.has(p_vehicle)) {
            _regroup(p_vehicle); // a vehicle placed on its own is a trainset of its own
        }
        emit_signal(vehicle_placed_signal, p_vehicle);
    }

    void RailVehicleServer::_place_axles(const RID &p_vehicle, const AxleFollower &p_centre) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL(tracks);
        const RailVehicleController *controller = _get_controller(*placement);
        const Ref<RailVehicleWheels> wheels =
                controller != nullptr ? controller->get_component(VehicleComponentType::COMPONENT_WHEELS)
                                      : Ref<VehicleComponent>();
        double axle_distance = 0.0;
        if (controller != nullptr && wheels.is_valid()) {
            // fAxleDist = clamp(max(BDist, ADist), 0.2, L - 0.2) (DynObj.cpp:2499-2502); the lower
            // bound wins for a vehicle shorter than both margins, where std::clamp is undefined
            axle_distance = MAX(
                    AXLE_DISTANCE_MARGIN, MIN(MAX(wheels->get_bogie_pivot_spacing(), wheels->get_bogie_axle_spacing()),
                                              controller->get_dimensions_length() - AXLE_DISTANCE_MARGIN));
        }
        const AxleFollower previous[AXLE_COUNT] = {placement->axles[AXLE_FRONT], placement->axles[AXLE_REAR]};
        const RID previous_listed = previous[placement->primary_axle].track;
        placement->axle_distance = axle_distance;
        placement->bogie_pivot_spacing = wheels.is_valid() ? wheels->get_bogie_pivot_spacing() : 0.0;
        placement->moved = true;
        placement->location_stale = true;
        placement->placement_unreported = true;
        for (int axle = AXLE_FRONT; axle < AXLE_COUNT; ++axle) {
            placement->axles[axle] = p_centre;
            _walk_axle(
                    placement->axles[axle], AXLE_SIDES[axle] * AXLE_HALF_DISTANCE_FACTOR * axle_distance, false,
                    nullptr);
        }
        const RID axle_tracks[AXLE_COUNT] = {placement->axles[AXLE_FRONT].track, placement->axles[AXLE_REAR].track};
        const RID listed = axle_tracks[placement->primary_axle];
        _place_body(p_vehicle, *placement);
        _track_changed(previous_listed);
        _track_changed(listed);
        // counted where each axle stands, not on the tracks it passed to get there: the original
        // counts those too (Move(false) still changes tracks, TrkFoll.cpp:88-91), but at load,
        // before any section has its events (TIsolated::AssignEvents(), Track.cpp:3559) - counted
        // here they would fire :busy and :free of sections the vehicle never stood on. The new
        // track first, as on a move, so a section both are in never reads empty.
        for (int axle = AXLE_FRONT; axle < AXLE_COUNT; ++axle) {
            tracks->track_axle_entered(axle_tracks[axle], p_vehicle);
            tracks->track_axle_left(previous[axle].track, p_vehicle);
        }
        tracks->track_report_vehicle_left(previous_listed, p_vehicle);
        tracks->track_report_vehicle_entered(listed, p_vehicle);
    }

    RailVehicleServer::AxleFollower RailVehicleServer::_vehicle_centre(const VehiclePlacement &p_placement) {
        AxleFollower centre = p_placement.axles[AXLE_REAR];
        _walk_axle(
                centre, AXLE_SIDES[AXLE_FRONT] * AXLE_HALF_DISTANCE_FACTOR * p_placement.axle_distance, false, nullptr);
        return centre;
    }

    void RailVehicleServer::_move_vehicle_alone(const RID &p_vehicle, const double p_distance) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const TrackServer *tracks = TrackServer::get_instance();
        if (placement == nullptr || tracks == nullptr ||
            !tracks->track_exists(placement->axles[placement->primary_axle].track)) {
            return;
        }
        _move_vehicle(p_vehicle, p_distance);
        placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement); // a listener of the track signals freed it
        if (RailVehicleController *controller = _get_controller(*placement); controller != nullptr) {
            controller->emit_position_changed_if_needed();
        }
        vehicle_report_placement(p_vehicle);
    }

    void RailVehicleServer::_move_vehicle(const RID &p_vehicle, const double p_distance) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        if (Math::is_zero_approx(p_distance)) {
            return;
        }
        // the primary axle changes only while both stand on one track, so the vehicle is never
        // listed on a track none of its axles is on; it is the second axle in the direction of
        // travel, so the AI does not clear the signal it passes too early (DynObj.cpp:2645-2655:
        // "żeby AI nie wyłączało sobie semafora za szybko")
        if (const RailVehicleController *controller = _get_controller(*placement);
            controller != nullptr && placement->axles[AXLE_FRONT].track == placement->axles[AXLE_REAR].track &&
            controller->get_speed() > PRIMARY_AXLE_SWITCH_SPEED) {
            placement->primary_axle = controller->get_velocity() >= 0.0 ? AXLE_REAR : AXLE_FRONT;
        }
        placement->moved = true;
        placement->location_stale = true;
        placement->placement_unreported = true;
        _track_changed(placement->axles[placement->primary_axle].track);
        // the leading axle first (DynObj.cpp:2656-2670) - it sets a switch on the way for the one
        // behind; this server's distance counts towards the rear, so a positive one leads with
        // the rear axle. The trailing axle goes as far as the leading one went, so the two stay
        // the axle distance apart where the leading one stopped at a track's end.
        const Axle leading = p_distance > 0.0 ? AXLE_REAR : AXLE_FRONT;
        const Axle trailing = leading == AXLE_REAR ? AXLE_FRONT : AXLE_REAR;
        LocalVector<TrackCrossing> crossings;
        const double walked = _walk_axle(placement->axles[leading], p_distance, true, &crossings);
        _report_crossings(p_vehicle, leading, crossings);
        placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement); // a listener of the track signals freed it
        crossings.clear();
        _walk_axle(placement->axles[trailing], walked, true, &crossings);
        _report_crossings(p_vehicle, trailing, crossings);
        placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        _place_body(p_vehicle, *placement);
        const RID listed = placement->axles[placement->primary_axle].track;
        _track_changed(listed);
        // a vehicle that started off, or turned back, on its track: its new travel along it
        const RailVehicleController *controller = _get_controller(*placement);
        if (controller == nullptr || controller->get_speed() <= STANDING_SPEED) {
            return;
        }
        const TrackServer::TravelDirection travel = placement->axles[placement->primary_axle].travel_sign > 0.0
                                                            ? TrackServer::TRAVEL_TOWARD_END
                                                            : TrackServer::TRAVEL_TOWARD_START;
        if (travel == placement->reported_travel && listed == placement->reported_track) {
            return;
        }
        placement->reported_travel = travel;
        placement->reported_track = listed;
        TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL(tracks);
        tracks->track_report_vehicle_started(listed, p_vehicle, travel);
    }

    /* Every axle counts on every track it comes onto, the primary one also moves the vehicle
     * between the tracks' lists - track by track, a track shorter than the step's travel
     * included; a moving vehicle comes onto each travelling along it, a standing one with none */
    void RailVehicleServer::_report_crossings(
            const RID &p_vehicle, const Axle p_axle, const LocalVector<TrackCrossing> &p_crossings) {
        TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL(tracks);
        for (const TrackCrossing &crossing: p_crossings) {
            // the new track first, so a section both belong to never reads empty
            tracks->track_axle_entered(crossing.entered, p_vehicle);
            tracks->track_axle_left(crossing.left, p_vehicle);
            VehiclePlacement *placement = vehicles.getptr(p_vehicle);
            if (placement == nullptr || !(placement->primary_axle == p_axle)) {
                continue; // freed by a listener, or an axle that only counts
            }
            const RailVehicleController *controller = _get_controller(*placement);
            TrackServer::TravelDirection travel = TrackServer::TRAVEL_NONE;
            if (controller != nullptr && controller->get_speed() > STANDING_SPEED) {
                travel = crossing.travel_sign > 0.0 ? TrackServer::TRAVEL_TOWARD_END : TrackServer::TRAVEL_TOWARD_START;
                placement->reported_travel = travel;
                placement->reported_track = crossing.entered;
            }
            _track_changed(crossing.left);
            _track_changed(crossing.entered);
            tracks->track_report_vehicle_left(crossing.left, p_vehicle);
            tracks->track_report_vehicle_entered(crossing.entered, p_vehicle, travel);
        }
    }

    template<typename Answers>
    bool RailVehicleServer::_trainset_any_doors(
            const RID &p_trainset, const RailVehicleController::Side p_side, Answers p_answers) const {
        const Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL_V(trainset, false);
        const RailVehicleController::Side other_side = p_side == RailVehicleController::SIDE_LEFT
                                                               ? RailVehicleController::SIDE_RIGHT
                                                               : RailVehicleController::SIDE_LEFT;
        for (const RID &vehicle: trainset->vehicles) {
            const VehiclePlacement *placement = vehicles.getptr(vehicle);
            const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
            if (controller == nullptr) {
                continue;
            }
            const RailVehicleDoors *doors = Object::cast_to<RailVehicleDoors>(
                    controller->get_component(VehicleComponentType::COMPONENT_DOORS).ptr());
            const bool *reversed = trainset->reversed.getptr(vehicle);
            if (doors != nullptr && p_answers(*doors, reversed != nullptr && *reversed ? other_side : p_side)) {
                return true;
            }
        }
        return false;
    }

    bool
    RailVehicleServer::trainset_has_door_open(const RID &p_trainset, const RailVehicleController::Side p_side) const {
        return _trainset_any_doors(
                p_trainset, p_side, [](const RailVehicleDoors &p_doors, const RailVehicleController::Side p_at) {
                    return p_doors.get_close_method() != RailVehicleDoors::CONTROLS_AUTOMATIC &&
                           !(p_at == RailVehicleController::SIDE_LEFT ? p_doors.get_left_door_closed()
                                                                      : p_doors.get_right_door_closed());
                });
    }

    bool RailVehicleServer::trainset_has_step_extended(
            const RID &p_trainset, const RailVehicleController::Side p_side) const {
        return _trainset_any_doors(
                p_trainset, p_side, [](const RailVehicleDoors &p_doors, const RailVehicleController::Side p_at) {
                    return p_doors.get_close_method() != RailVehicleDoors::CONTROLS_AUTOMATIC &&
                           (p_at == RailVehicleController::SIDE_LEFT ? p_doors.get_left_step_position()
                                                                     : p_doors.get_right_step_position()) > 0.0;
                });
    }

    bool
    RailVehicleServer::trainset_has_door_permit(const RID &p_trainset, const RailVehicleController::Side p_side) const {
        return _trainset_any_doors(
                p_trainset, p_side, [](const RailVehicleDoors &p_doors, const RailVehicleController::Side p_at) {
                    return p_doors.get_permit_required() &&
                           (p_at == RailVehicleController::SIDE_LEFT ? p_doors.get_left_open_permit()
                                                                     : p_doors.get_right_open_permit());
                });
    }

    RID RailVehicleServer::trainset_get_head(const RID &p_trainset) const {
        const Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL_V(trainset, RID());
        return trainset->head;
    }

    RailVehicleServer::TrainsetType RailVehicleServer::trainset_get_type(const RID &p_trainset) const {
        const Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL_V(trainset, TRAINSET_TYPE_NONE);
        return trainset->type;
    }

    void RailVehicleServer::trainset_set_classifier(const Ref<RailVehicleTrainsetClassifier> &p_classifier) {
        ERR_FAIL_COND(p_classifier.is_null());
        classifier = p_classifier;
        // taken first: working one out announces it, and a listener may change the trainsets
        Vector<RID> listed;
        for (const KeyValue<RID, Trainset> &trainset: trainsets) {
            listed.push_back(trainset.key);
        }
        for (const RID &trainset: listed) {
            _update_trainset(trainset);
        }
    }

    bool RailVehicleServer::vehicle_is_reversed_in_trainset(const RID &p_vehicle) const {
        const RID *trainset = vehicle_trainsets.getptr(p_vehicle);
        ERR_FAIL_NULL_V_MSG(trainset, false, "The vehicle is in no trainset.");
        const bool *reversed = trainsets[*trainset].reversed.getptr(p_vehicle);
        return reversed != nullptr && *reversed;
    }

    TrackServer::Direction RailVehicleServer::trainset_vehicle_get_direction(const RID &p_vehicle) const {
        return vehicle_is_reversed_in_trainset(p_vehicle) ? TrackServer::DIRECTION_REVERSED
                                                          : TrackServer::DIRECTION_NORMAL;
    }

    /* A master controller alone is no driving cab: a unit's middle wagon has one and no cab (EN57's s) */
    bool RailVehicleServer::vehicle_has_driving_cabin(const RID &p_vehicle) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        return controller != nullptr &&
               controller->get_rail_component(RailVehicleComponentType::COMPONENT_MASTER_CONTROLLER).is_valid() &&
               _vehicle_find_cabin(
                       p_vehicle,
                       {RailVehicleCabinKind::RAIL_VEHICLE_CABIN_FRONT, RailVehicleCabinKind::RAIL_VEHICLE_CABIN_REAR})
                       .is_valid();
    }

    bool RailVehicleServer::_is_in_command(const RID &p_vehicle) const {
        if (!vehicle_has_driving_cabin(p_vehicle)) {
            return false;
        }
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const Ref<RailVehicleMasterController> master =
                _get_controller(*placement)->get_rail_component(RailVehicleComponentType::COMPONENT_MASTER_CONTROLLER);
        return placement->driver.is_valid() || master->is_cabin_master();
    }

    void RailVehicleServer::_trainset_follow_command(const RID &p_vehicle) {
        const RID trainset = vehicle_get_trainset(p_vehicle);
        if (!trainset.is_valid()) {
            return;
        }
        if (_is_in_command(p_vehicle)) {
            trainsets[trainset].commanding = p_vehicle;
        }
        _update_trainset(trainset);
    }

    void RailVehicleServer::_update_trainset(const RID &p_trainset) {
        Trainset *trainset = trainsets.getptr(p_trainset);
        ERR_FAIL_NULL(trainset);
        Vector<RID> line = trainset->vehicles;
        const int64_t count = line.size();
        // which way each faces with line[0] taken for the front: towards the next one by its rear
        // or towards the one before by its front
        Vector<bool> reversed;
        reversed.resize(count);
        reversed.fill(false);
        for (int64_t index = 0; count > 1 && index < count; ++index) {
            const VehiclePlacement *placement = vehicles.getptr(line[index]);
            const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
            if (controller == nullptr) {
                continue;
            }
            const RID toward = index + 1 < count ? line[index + 1] : line[index - 1];
            const RailVehicleController::CouplerEnd facing_back = index + 1 < count
                                                                          ? RailVehicleController::COUPLER_END_REAR
                                                                          : RailVehicleController::COUPLER_END_FRONT;
            const RailVehicleController::CouplerEnd facing_away = RailVehicleController::opposite_end(facing_back);
            const Ref<RailVehicleController> coupled_away = controller->is_coupled(facing_away)
                                                                    ? controller->get_coupled_controller(facing_away)
                                                                    : Ref<RailVehicleController>();
            reversed.set(index, coupled_away.is_valid() && coupled_away->get_rid() == toward);
        }
        // how far from each end the nearest vehicle with a driving cab is - count with none - and
        // the first vehicle whose way of facing the trainset already knows
        int64_t from_front = count;
        int64_t from_back = count;
        int64_t reference = -1;
        for (int64_t index = 0; index < count; ++index) {
            if (vehicle_has_driving_cabin(line[index])) {
                from_front = MIN(from_front, index);
                from_back = count - 1 - index;
            }
            if (reference < 0 && trainset->reversed.has(line[index])) {
                reference = index;
            }
        }
        // the head is the end that ranks higher (the rules in _update_trainset()'s declaration);
        // ends of one rank keep the way the trainset faced
        bool head_last = false;
        if (count > 1) {
            const auto rank = [&](const RID &p_end, const int64_t p_cab_distance) {
                const bool in_command = _is_in_command(p_end);
                return std::make_tuple(in_command && p_end == trainset->commanding, in_command, -p_cab_distance);
            };
            const auto front = rank(line[0], from_front);
            const auto back = rank(line[count - 1], from_back);
            head_last = front != back
                                ? back > front
                                : reference >= 0 && reversed[reference] != *trainset->reversed.getptr(line[reference]);
        }
        if (head_last) {
            line.reverse();
            reversed.reverse();
            for (int64_t index = 0; index < count; ++index) {
                reversed.set(index, !reversed[index]);
            }
        }
        trainset->vehicles = line;
        trainset->reversed.clear();
        TypedArray<RID> ordered;
        for (int64_t index = 0; index < count; ++index) {
            ordered.push_back(line[index]);
            trainset->reversed.insert(line[index], reversed[index]);
        }
        trainset->type = count > 0 ? classifier->classify(ordered) : TRAINSET_TYPE_NONE;
        trainset->length = 0.0;
        for (const RID &vehicle: line) {
            const VehiclePlacement *placement = vehicles.getptr(vehicle);
            const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
            if (controller != nullptr) {
                trainset->length += controller->get_dimensions_length();
            }
        }
        const RID head = count > 0 ? line[0] : RID();
        if (head != trainset->head) {
            trainset->head = head;
            emit_signal(trainset_head_changed_signal, p_trainset);
        }
    }

    /* TDynamicObject::move_set() (DynObj.cpp:4302) moves every vehicle by the distance times its
     * own DirectionGet(); here the way is the given vehicle's front, and each coupled vehicle's
     * sign says whether it stands the same way round. The leading vehicle goes first, so that a
     * switch on the way is set once for all of them. The couplers need nothing: the next sub-step
     * refreshes every location and neighbour before any force. */
    void RailVehicleServer::vehicle_move(const RID &p_vehicle, const double p_distance) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        if (placement == nullptr) {
            return;
        }
        // per end of the vehicle, its coupled neighbours outwards and the sign of the distance each
        // moves; a vehicle without its simulation has no couplers to follow
        Vector<RID> sides[2];
        Vector<double> signs[2];
        if (RailVehicleController *controller = _get_controller(*placement); controller != nullptr) {
            for (const RailVehicleController::CouplerEnd side:
                 {RailVehicleController::COUPLER_END_FRONT, RailVehicleController::COUPLER_END_REAR}) {
                RailVehicleController *vehicle = controller;
                RailVehicleController::CouplerEnd end = side;
                double sign = 1.0;
                while (vehicle->is_coupled_by(end, RailVehicleController::COUPLING_FLAG_COUPLER)) {
                    const RailVehicleController::CouplerEnd entered = vehicle->get_coupled_end(end);
                    vehicle = vehicle->get_coupled_controller(end).ptr();
                    // entered by the same end it was left by: that neighbour stands the other way round
                    if (entered == end) {
                        sign = -sign;
                    }
                    end = RailVehicleController::opposite_end(entered);
                    sides[side].push_back(vehicle->get_rid());
                    signs[side].push_back(sign);
                }
            }
        }
        // the side the vehicles move towards leads, from its far end in; _move_vehicle_alone()
        // measures towards the rear, as vehicle_process_movement() does
        const RailVehicleController::CouplerEnd leading =
                p_distance > 0.0 ? RailVehicleController::COUPLER_END_FRONT : RailVehicleController::COUPLER_END_REAR;
        const RailVehicleController::CouplerEnd trailing = RailVehicleController::opposite_end(leading);
        for (int index = static_cast<int>(sides[leading].size() - 1); index >= 0; index--) {
            _move_vehicle_alone(sides[leading][index], -p_distance * signs[leading][index]);
        }
        _move_vehicle_alone(p_vehicle, -p_distance);
        for (int index = 0; index < sides[trailing].size(); index++) {
            _move_vehicle_alone(sides[trailing][index], -p_distance * signs[trailing][index]);
        }
    }

    double RailVehicleServer::_walk_axle(
            AxleFollower &p_axle, const double p_distance, const bool p_force_switch_state,
            LocalVector<TrackCrossing> *p_crossings) {
        if (Math::is_zero_approx(p_distance)) {
            return 0.0;
        }
        TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL_V(tracks, 0.0);

        RID current_track = p_axle.track;
        TrackServer::SwitchTrack current_switch_track = p_axle.switch_track;
        bool current_is_switch = p_axle.track_is_switch;
        // Length of the occupied branch, kept across the loop: it used to be asked twice for the
        // same track on every step.
        double current_length = tracks->track_get_length(current_track, current_switch_track);
        double current_track_offset = CLAMP(p_axle.track_offset, 0.0, current_length);
        TrackServer::Direction current_track_direction = p_axle.track_direction;
        bool beyond_track_end = false;
        double remaining = Math::abs(p_distance);
        const double request_sign = p_distance < 0.0 ? -1.0 : 1.0;
        Vector3 start_point;
        if (diagnostics && p_force_switch_state) {
            tracks->track_sample_position(current_track, current_switch_track, current_track_offset, start_point);
        }
        // Convert movement relative to the vehicle front into curve offset movement. Positive sign
        // moves toward the branch end, negative toward the branch start.
        double movement_sign = (current_track_direction == TrackServer::DIRECTION_NORMAL ? -1.0 : 1.0) * request_sign;

        while (remaining > MOVEMENT_EPSILON) {
            // track_get_length() returns 0 for a track that is gone, so this covers track_exists()
            if (current_length <= 0.0) {
                break;
            }

            // The endpoint this movement heads toward on the occupied branch.
            const double distance_to_endpoint =
                    movement_sign > 0.0 ? current_length - current_track_offset : current_track_offset;
            int endpoint_index = 0;
            if (current_is_switch) {
                endpoint_index = movement_sign > 0.0
                                         ? tracks->track_get_branch_end_endpoint(current_track, current_switch_track)
                                         : tracks->track_get_branch_start_endpoint(current_track, current_switch_track);
                // Reversing through a switch blade on a non-active branch keeps the branch the
                // vehicle already occupies and forces the switch back.
                const RID current_switch = tracks->track_get_switch(current_track);
                if (tracks->switch_get_active_track(current_switch) != current_switch_track) {
                    const double requested_distance = MIN(remaining, distance_to_endpoint);
                    const double next_offset_on_track = current_track_offset + (movement_sign * requested_distance);
                    const double blade_boundary_offset =
                            tracks->track_get_blade_boundary_offset(current_track, current_switch_track);
                    if (p_force_switch_state && current_track_offset > blade_boundary_offset &&
                        next_offset_on_track <= blade_boundary_offset) {
                        tracks->switch_set_active_track(current_switch, current_switch_track);
                    }
                }
            } else {
                endpoint_index = movement_sign > 0.0 ? TrackServer::CURVE1_P2 : TrackServer::CURVE1_P1;
            }

            // Hot path: an ordinary step stays within the current branch and never asks topology
            // for the next track.
            if (remaining <= distance_to_endpoint) {
                current_track_offset += movement_sign * remaining;
                remaining = 0.0;
                break;
            }

            current_track_offset = movement_sign > 0.0 ? current_length : 0.0;
            remaining -= distance_to_endpoint;

            // Large init/debug jumps cross endpoints by following the single unambiguous
            // connection. An ambiguous node stops the movement at the endpoint.
            RID next_track;
            int next_endpoint = 0;
            if (!_motion_connection(current_track, endpoint_index, p_force_switch_state, next_track, next_endpoint)) {
                // nothing connected at all, not an ambiguous node: the vehicle runs off the rails
                beyond_track_end = tracks->track_get_endpoint_connections(
                                                 current_track, static_cast<TrackServer::EndpointIndex>(endpoint_index))
                                           .is_empty();
                break;
            }

            const RID left_track = current_track;
            current_track = next_track;
            current_is_switch = tracks->track_is_switch(current_track);
            // The connection endpoint is where the vehicle enters the next track; on a switch it
            // also says which branch it now occupies.
            if (current_is_switch) {
                current_switch_track = tracks->track_get_endpoint_branch(
                        current_track, static_cast<TrackServer::EndpointIndex>(next_endpoint));
                const bool entered_at_end =
                        next_endpoint == tracks->track_get_branch_end_endpoint(current_track, current_switch_track);
                movement_sign = entered_at_end ? -1.0 : 1.0;
            } else {
                current_switch_track = TrackServer::TRACK_COMMON;
                movement_sign = next_endpoint == TrackServer::CURVE1_P2 ? -1.0 : 1.0;
            }
            // Entering at the branch start means the offset grows; entering at the branch end
            // means it decreases from the branch length.
            current_length = tracks->track_get_length(current_track, current_switch_track);
            current_track_offset = movement_sign > 0.0 ? 0.0 : current_length;
            current_track_direction = movement_sign * request_sign < 0.0 ? TrackServer::DIRECTION_NORMAL
                                                                         : TrackServer::DIRECTION_REVERSED;
            if (p_crossings != nullptr) {
                p_crossings->push_back({left_track, current_track, movement_sign});
            }
        }

        p_axle.track = current_track;
        p_axle.track_is_switch = current_is_switch;
        p_axle.travel_sign = movement_sign;
        p_axle.track_offset = current_track_offset;
        p_axle.track_direction = current_track_direction;
        p_axle.switch_track = current_switch_track;
        p_axle.beyond_track_end = beyond_track_end;
        const double walked = Math::abs(p_distance) - remaining;
        if (diagnostics && p_force_switch_state) {
            _check_movement(p_axle, start_point, walked);
        }
        return request_sign * walked;
    }

    /* Diagnostics: an axle must move in the world by the distance it moved along the track (a
     * step is far shorter than any curve radius, so the chord equals the arc) - a mismatch shifts
     * the simulated location and kicks the coupled vehicles. */
    void
    RailVehicleServer::_check_movement(const AxleFollower &p_axle, const Vector3 &p_start, const double p_moved) const {
        TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL(tracks);
        Vector3 end_point;
        if (!tracks->track_sample_position(p_axle.track, p_axle.switch_track, p_axle.track_offset, end_point)) {
            return;
        }
        const double world_moved = p_start.distance_to(end_point);
        if (Math::abs(world_moved - p_moved) > DIAGNOSTICS_MOVE_TOLERANCE) {
            UtilityFunctions::push_error(
                    vformat("RailVehicleServer: moved %.4f m in the world instead of %.4f m on track %s (offset %.3f)",
                            world_moved, p_moved, tracks->track_get_name(p_axle.track), p_axle.track_offset));
        }
    }

    /* Where the vehicle's body is: hung between its two axles, as the original computes it
     * (DynObj.cpp:2671-2716). Composed once where the axles move and handed to VehicleServer as
     * the vehicle's place in the world (vehicle_set_transform()), with the track under it for its
     * physics */
    void RailVehicleServer::_place_body(const RID &p_vehicle, VehiclePlacement &p_placement) {
        const TrackServer *tracks = TrackServer::get_instance();
        VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL(vehicle_server);
        RailVehicleController *controller = _get_controller(p_placement);
        const AxleFollower &front = p_placement.axles[AXLE_FRONT];
        const AxleFollower &rear = p_placement.axles[AXLE_REAR];
        const AxleFollower &primary = p_placement.axles[p_placement.primary_axle];
        const bool on_track = tracks != nullptr && tracks->track_exists(primary.track);
        Transform3D body;
        if (on_track) {
            Vector3 front_origin;
            Vector3 front_heading;
            Vector3 rear_origin;
            Vector3 rear_heading;
            _axle_origin_heading(front, front_origin, front_heading);
            _axle_origin_heading(rear, rear_origin, rear_heading);
            // the axles' cants, each signed for the way it stands on its track, and the body
            // leaning by their mean (Roll() * 0.5, DynObj.cpp:2690; ts.dHrail, :3167)
            const double cant = Math::deg_to_rad(AXLE_ROLL_MEAN_FACTOR * (_axle_roll(front) + _axle_roll(rear)));
            Vector3 body_forward = front_origin - rear_origin;
            if (body_forward.is_zero_approx()) {
                // axles at one point - a vehicle whose spacings are unknown yet - is the track there
                body = _axle_transform(front);
            } else {
                // vFront between the outer axles, vLeft level, vUp square to both, then the
                // cant about vFront; the centre midway between the axles (DynObj.cpp:2673-2697).
                // The original also takes fAdjustment = |vFront| - fAxleDist here (:2677) and uses
                // it nowhere (its uses, :2659-2684, are commented out): not ported.
                body_forward.normalize();
                Vector3 reference_up(0.0, 1.0, 0.0);
                if (Math::abs(body_forward.dot(reference_up)) > UP_PARALLEL_DOT_LIMIT) {
                    reference_up = Vector3(1.0, 0.0, 0.0);
                }
                const Vector3 z_axis = -body_forward;
                const Vector3 x_axis = reference_up.cross(z_axis).normalized();
                const Vector3 y_axis = z_axis.cross(x_axis).normalized();
                body = Transform3D(
                        Basis(x_axis, y_axis, z_axis).orthonormalized().rotated(body_forward, cant).orthonormalized(),
                        (front_origin + rear_origin) * AXLE_MIDPOINT_FACTOR);
            }
            // ts.R from the yaw difference of the axles - over the pivot spacing (BDist), not
            // the axle distance it was measured over, as the original divides it
            // (DynObj.cpp:3145-3161)
            // yaw as the original turns its models, atan2(-x, z) (modelRot.z, DynObj.cpp:2687)
            const double yaw_difference = Math::wrapf(
                    Math::atan2(-front_heading.x, front_heading.z) - Math::atan2(-rear_heading.x, rear_heading.z),
                    -Math::PI, Math::PI);
            const double pivot_spacing = p_placement.bogie_pivot_spacing;
            double radius = 0.0;
            if (!Math::is_zero_approx(Math::sin(yaw_difference * CURVE_RADIUS_HALF_FACTOR))) {
                radius = -CURVE_RADIUS_HALF_FACTOR * pivot_spacing /
                         Math::sin(yaw_difference * CURVE_RADIUS_HALF_FACTOR);
            }
            if (Math::abs(radius) > CURVE_RADIUS_LIMIT) {
                radius = 0.0;
            }
            p_placement.track_curve = Vector2(radius, cant);
        } else {
            p_placement.track_curve = Vector2();
        }
        if (controller != nullptr) {
            // a derailed body beside its track, across it on the level, and below it
            // (TDynamicObject::Move(), DynObj.cpp:2706-2709)
            const Vector2 offset = controller->get_body_offset();
            const Vector3 left = -body.basis.get_column(0);
            body.origin += Vector3(left.x, 0.0, left.z) * offset.x + Vector3(0.0, offset.y, 0.0);
        }
        vehicle_server->vehicle_set_transform(p_vehicle, body);
        if (controller == nullptr) {
            return;
        }
        if (!on_track) {
            return;
        }
        // the track under it for its physics, as TDynamicObject::Update() hands it to the Mover
        // (DynObj.cpp:3145-3240): the curve between the axles, the rise towards the front
        // (ts.dHtrack = -vFront.y), and the gauge, friction, kind and damage of MyTrack - the
        // primary axle's track
        RailVehicleController::TrackConditions conditions;
        conditions.radius = p_placement.track_curve.x;
        conditions.cant = p_placement.track_curve.y;
        conditions.grade = body.basis.get_column(2).y;
        conditions.gauge = tracks->track_get_width(primary.track);
        // times the scenery's multiplier and the weather's (tp.friction, DynObj.cpp:3176)
        const SimulationServer *simulation = SimulationServer::get_instance();
        conditions.friction = tracks->track_get_friction(primary.track) *
                              (simulation != nullptr ? simulation->get_friction() *
                                                               simulation->simulation_get_weather_friction_factor()
                                                     : 1.0);
        conditions.group = tracks->track_get_group(primary.track);
        conditions.damage = tracks->track_get_damage_flag(primary.track);
        // either axle run off a track's end has the vehicle off the rails - the leading one does
        // first, while the primary one is the trailing one (TTrack::NullCreate(), TrkFoll.cpp:79-83)
        if (front.beyond_track_end || rear.beyond_track_end) {
            conditions.damage.set_flag(TrackServer::TRACK_DAMAGE_NO_RAIL);
        }
        controller->set_track_conditions(conditions);
    }

    Transform3D
    RailVehicleServer::bogie_get_transform(const RID &p_vehicle, const RailVehicleWheels::Bogie p_bogie) const {
        // the bogie comes from scripts as a bare int
        ERR_FAIL_INDEX_V(p_bogie, AXLE_COUNT, Transform3D());
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const TrackServer *tracks = TrackServer::get_instance();
        if (placement == nullptr || tracks == nullptr ||
            !tracks->track_exists(placement->axles[placement->primary_axle].track)) {
            return Transform3D();
        }
        // BOGIE_FRONT is the front axle's, BOGIE_REAR the rear one's
        return _axle_transform(placement->axles[p_bogie]);
    }

    bool
    RailVehicleServer::_axle_track_frame(const AxleFollower &p_axle, Vector3 &p_r_point, Vector3 &p_r_forward) const {
        const TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL_V(tracks, false);
        // linear on purpose: the cubic interpolation has no neighbour point at the curve ends, so
        // the position advanced there only about 60% of the offset - every vehicle lost
        // centimetres at each track joint, which kicked the trainset through its couplers
        // (track_sample_position() is Curve3D::sample_baked(offset, false))
        if (!tracks->track_sample_position(p_axle.track, p_axle.switch_track, p_axle.track_offset, p_r_point)) {
            return false;
        }
        const double length = tracks->track_get_length(p_axle.track, p_axle.switch_track);
        const double safe_offset = CLAMP(p_axle.track_offset, 0.0, length);
        const double sample_distance = MIN(HEADING_SAMPLE_DISTANCE, length);
        double previous_offset = CLAMP(safe_offset - sample_distance, 0.0, length);
        double next_offset = CLAMP(safe_offset + sample_distance, 0.0, length);
        if (Math::is_equal_approx(previous_offset, next_offset)) {
            previous_offset = 0.0;
            next_offset = length;
        }
        Vector3 next_point;
        Vector3 previous_point;
        tracks->track_sample_position(p_axle.track, p_axle.switch_track, next_offset, next_point);
        tracks->track_sample_position(p_axle.track, p_axle.switch_track, previous_offset, previous_point);
        p_r_forward = next_point - previous_point;
        if (p_r_forward.length_squared() <= HEADING_MIN_LENGTH_SQUARED) {
            p_r_forward = Vector3(0.0, 0.0, -1.0);
        } else {
            p_r_forward = p_r_forward.normalized();
        }
        return true;
    }

    /* The cant turns the basis about the forward and the reversal by a half turn about its up,
     * so -Z of _axle_transform() is the forward, or its opposite on a reversed axle */
    void RailVehicleServer::_axle_origin_heading(
            const AxleFollower &p_axle, Vector3 &p_r_origin, Vector3 &p_r_heading) const {
        Vector3 forward;
        if (!_axle_track_frame(p_axle, p_r_origin, forward)) {
            p_r_origin = Vector3();
            p_r_heading = Vector3(0.0, 0.0, -1.0);
            return;
        }
        p_r_origin.y += static_cast<real_t>(TrackServer::get_instance()->get_rail_height());
        p_r_heading = p_axle.track_direction == TrackServer::DIRECTION_REVERSED ? -forward : forward;
    }

    Transform3D RailVehicleServer::_axle_transform(const AxleFollower &p_axle) const {
        TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL_V(tracks, Transform3D());
        Vector3 origin;
        Vector3 forward;
        if (!_axle_track_frame(p_axle, origin, forward)) {
            return Transform3D();
        }
        const double length = tracks->track_get_length(p_axle.track, p_axle.switch_track);
        const double safe_offset = CLAMP(p_axle.track_offset, 0.0, length);

        Vector3 reference_up(0.0, 1.0, 0.0);
        if (Math::abs(forward.dot(reference_up)) > UP_PARALLEL_DOT_LIMIT) {
            reference_up = Vector3(1.0, 0.0, 0.0);
        }

        const Vector3 z_axis = -forward;
        const Vector3 x_axis = reference_up.cross(z_axis).normalized();
        const Vector3 y_axis = z_axis.cross(x_axis).normalized();
        const Vector2 rolls = tracks->track_get_roll(p_axle.track, p_axle.switch_track);
        const double roll =
                length <= 0.0 ? rolls.x : Math::lerp(rolls.x, rolls.y, CLAMP(safe_offset / length, 0.0, 1.0));
        Transform3D track_transform(
                Basis(x_axis, y_axis, z_axis)
                        .orthonormalized()
                        .rotated(forward, static_cast<real_t>(Math::deg_to_rad(roll)))
                        .orthonormalized(),
                origin);
        if (p_axle.track_direction == TrackServer::DIRECTION_REVERSED) {
            track_transform.basis =
                    track_transform.basis.rotated(track_transform.basis.get_column(1).normalized(), Math::PI)
                            .orthonormalized();
        }
        track_transform.origin.y += static_cast<real_t>(tracks->get_rail_height());
        return track_transform;
    }

    double RailVehicleServer::_axle_roll(const AxleFollower &p_axle) const {
        TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL_V(tracks, 0.0);
        const double length = tracks->track_get_length(p_axle.track, p_axle.switch_track);
        if (length <= 0.0) {
            return 0.0;
        }
        const Vector2 rolls = tracks->track_get_roll(p_axle.track, p_axle.switch_track);
        const double roll = Math::lerp(
                static_cast<double>(rolls.x), static_cast<double>(rolls.y),
                CLAMP(p_axle.track_offset / length, 0.0, 1.0));
        // a track run backwards has its roll the other way (TTrackFollower::ComputatePosition(),
        // TrkFoll.cpp:270-275)
        return p_axle.track_direction == TrackServer::DIRECTION_REVERSED ? -roll : roll;
    }

    Dictionary RailVehicleServer::vehicle_get_track_position(const RID &p_vehicle) const {
        Dictionary result;
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const TrackServer *tracks = TrackServer::get_instance();
        const AxleFollower *primary = placement != nullptr ? &placement->axles[placement->primary_axle] : nullptr;
        if (primary == nullptr || tracks == nullptr || !tracks->track_exists(primary->track)) {
            result["track_rid"] = RID();
            result["along"] = 0.0;
            return result;
        }
        result["track_rid"] = primary->track;
        // moving forward decreases the offset on a track run in its normal direction
        result["along"] = primary->track_direction == TrackServer::DIRECTION_NORMAL ? -primary->track_offset
                                                                                    : primary->track_offset;
        return result;
    }

    TypedArray<TrackRouteSegment>
    RailVehicleServer::vehicle_trace_route(const RID &p_vehicle, const int p_direction, const double p_distance) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        TrackServer *tracks = TrackServer::get_instance();
        const AxleFollower *primary = placement != nullptr ? &placement->axles[placement->primary_axle] : nullptr;
        if (primary == nullptr || tracks == nullptr || !tracks->track_exists(primary->track)) {
            return TypedArray<TrackRouteSegment>();
        }
        const double length = tracks->track_get_length(primary->track, primary->switch_track);
        const double offset = CLAMP(primary->track_offset, 0.0, length);
        // as _walk_axle(): positive moves toward the branch end. Its distance counts from the
        // rear, the vehicle's front (the mover's V > 0) is its negative (vehicle_process_movement())
        const bool toward_end = (primary->track_direction == TrackServer::DIRECTION_NORMAL) == (p_direction >= 0);
        // the track it stands on is entered behind it; its branch is where it stands, not a setting
        const double start = (toward_end ? length - offset : offset) - length;
        return tracks->track_trace_route(primary->track, primary->switch_track, false, toward_end, start, p_distance);
    }

    Ref<RailVehicleNeighbour> RailVehicleServer::vehicle_find_vehicle(
            const RID &p_vehicle, const RailVehicleController::CouplerEnd p_end, const double p_distance) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const TrackServer *tracks = TrackServer::get_instance();
        if (placement == nullptr || tracks == nullptr ||
            !tracks->track_exists(placement->axles[placement->primary_axle].track)) {
            return Ref<RailVehicleNeighbour>();
        }
        RID found;
        RailVehicleController::CouplerEnd found_end = RailVehicleController::COUPLER_END_FRONT;
        double found_distance = 0.0;
        LocalVector<RID> scanned_tracks;
        if (!_find_vehicle(
                    p_vehicle, *placement, p_end, p_distance, found, found_end, found_distance, scanned_tracks)) {
            return Ref<RailVehicleNeighbour>();
        }
        Ref<RailVehicleNeighbour> neighbour;
        neighbour.instantiate();
        neighbour->set_vehicle_rid(found);
        neighbour->set_end(found_end);
        neighbour->set_distance(found_distance);
        return neighbour;
    }

    double RailVehicleServer::coupler_get_distance(const RID &p_vehicle, const RID &p_other) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const VehiclePlacement *other = vehicles.getptr(p_other);
        RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        RailVehicleController *other_controller = other != nullptr ? _get_controller(*other) : nullptr;
        if (controller == nullptr || other_controller == nullptr) {
            return Math::INF;
        }
        return controller->get_coupler_distance(Ref<RailVehicleController>(other_controller));
    }

    Dictionary RailVehicleServer::vehicle_get_curve(const RID &p_vehicle) const {
        Dictionary result;
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const Vector2 curve = placement != nullptr ? placement->track_curve : Vector2();
        result["radius"] = curve.x;
        result["cant"] = curve.y;
        return result;
    }

    /* The next track (TrackServer::track_find_next()); entering a switch from a branch side
     * physically selects that branch, so it is forced here - after the connection was proven
     * unique, so an ambiguous node cannot change switch state as a side effect. */
    bool RailVehicleServer::_motion_connection(
            const RID &p_track, const int p_endpoint_index, const bool p_force_switch_state, RID &p_track_out,
            int &p_endpoint_out) {
        TrackServer *tracks = TrackServer::get_instance();
        if (tracks == nullptr) {
            return false;
        }
        int forced_switch_track = TrackServer::NO_FORCED_SWITCH_TRACK;
        if (!tracks->track_find_next(p_track, p_endpoint_index, p_track_out, p_endpoint_out, forced_switch_track)) {
            return false;
        }
        if (!p_force_switch_state || forced_switch_track == TrackServer::NO_FORCED_SWITCH_TRACK) {
            return true;
        }
        const RID entered_switch = tracks->track_get_switch(p_track_out);
        const auto forced = static_cast<TrackServer::SwitchTrack>(forced_switch_track);
        if (!(tracks->switch_get_active_track(entered_switch) == forced)) {
            tracks->switch_set_active_track(entered_switch, forced);
        }
        return true;
    }

    /* The whole step of every registered vehicle, in the phase order of the original's
     * vehicle_table::update() (DynObj.cpp:8686-8724): locations and neighbours once, then the
     * forces of all before the movement of all in each sub-iteration.
     *
     * It runs on the rendered frame, not on Godot's fixed tick, exactly like the original - on the
     * fixed tick the same step ran several times per frame to catch up and the vehicles juddered.
     * The vehicles are handed their new placement at the end of this (apply_track_placement)
     * rather than pulling it themselves on their own beat. */
    void RailVehicleServer::vehicle_process_movement(const RID &p_vehicle, const double p_delta) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        if (placement == nullptr) {
            return;
        }
        const TrackServer *tracks = TrackServer::get_instance();
        const RID track = placement->axles[placement->primary_axle].track;
        if (track.is_valid() && (tracks == nullptr || !tracks->track_exists(track))) {
            return;
        }
        RailVehicleController *controller = _get_controller(*placement);
        if (controller == nullptr) {
            return;
        }
        // the controller's distance is front-relative (it mirrors the mover's V); this server's
        // track-offset math is rear-relative - negate at the boundary
        const double distance = -controller->process_movement(p_delta);
        _move_vehicle(p_vehicle, distance);
    }

    void RailVehicleServer::_track_changed(const RID &p_track) {
        if (p_track.is_valid()) {
            track_change_serials[p_track] = ++track_change_serial;
        }
    }

    void RailVehicleServer::_on_topology_changed() {
        topology_change_serial = ++track_change_serial;
    }

    void RailVehicleServer::_on_switch_active_track_changed(const RID &p_switch, const int p_active_track) {
        TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL(tracks);
        _track_changed(tracks->switch_get_track(p_switch));
    }

    void RailVehicleServer::_on_track_curves_changed(const RID &p_track) {
        const TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL(tracks);
        const TypedArray<RID> on_track = tracks->track_get_vehicles(p_track);
        for (int64_t i = 0; i < on_track.size(); ++i) {
            const RID vehicle = on_track[i];
            VehiclePlacement *placement = vehicles.getptr(vehicle);
            if (placement == nullptr) {
                continue;
            }
            placement->moved = true;
            placement->location_stale = true;
            placement->placement_unreported = true;
            _place_body(vehicle, *placement);
        }
        _track_changed(p_track);
    }

    void RailVehicleServer::vehicle_report_position(const RID &p_vehicle) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        if (placement->moved) {
            if (RailVehicleController *controller = _get_controller(*placement); controller != nullptr) {
                controller->emit_position_changed_if_needed();
            }
        }
        placement->moved = false;
    }

    /* A vehicle that has not moved keeps its location, sampling the track is not needed. */
    void RailVehicleServer::vehicle_update_location(const RID &p_vehicle) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        if (placement->location_stale) {
            if (RailVehicleController *controller = _get_controller(*placement); controller != nullptr) {
                controller->update_location();
            }
        }
        placement->location_stale = false;
    }

    void RailVehicleServer::vehicle_update_neighbours(const RID &p_vehicle) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        _update_neighbours(p_vehicle, *placement);
    }

    void RailVehicleServer::vehicle_collect_current(const RID &p_vehicle, const double p_delta) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        RailVehicleController *controller = _get_controller(*placement);
        ERR_FAIL_NULL(controller);
        // the pantographs at the wire the vehicle now stands under, before its circuits run on
        // what they collect (LIBMASZYNA_SPLIT_SPECS.md, 1)
        // only a vehicle standing on a track is under a wire, as every one of the original's is
        if (const Ref<RailVehicleEnginePowerSource> power_source =
                    controller->get_rail_component(RailVehicleComponentType::COMPONENT_ENGINE_POWER_SOURCE);
            power_source.is_valid() && placement->axles[placement->primary_axle].track.is_valid()) {
            const VehicleServer *vehicle_server = VehicleServer::get_instance();
            ERR_FAIL_NULL(vehicle_server);
            // taken once for every pantograph below
            TractionServer *traction = TractionServer::get_instance();
            const Transform3D frame = vehicle_server->vehicle_get_transform(p_vehicle);
            VehiclePlacement *powered = vehicles.getptr(p_vehicle);
            // half the FIZ's slider (Power: CSW=, DynObj.cpp:5630) - none without it, as in the original
            const double half_width = 0.5 * power_source->get_current_collector_sliding_width();
            const double pressure = power_source->get_collector_pantograph_tank_pressure();
            double speed_factor = 0.0;
            const Ref<RailVehiclePowerSupply> power_supply =
                    controller->get_rail_component(RailVehicleComponentType::COMPONENT_POWER_SUPPLY);
            if (pressure > power_source->get_current_collector_pantograph_rising_pressure() &&
                power_supply.is_valid() &&
                (power_supply->get_power24_available() || power_supply->get_power110_available())) {
                speed_factor = MAX(0.0, PANTOGRAPH_RAISE_RATE * pressure * p_delta);
            }
            const bool active[2] = {
                    power_source->get_collector_pantograph_first_active(),
                    power_source->get_collector_pantograph_second_active()};
            // the vehicle's own pantographs, each raised and fed through its channel of the source
            const Ref<RailVehiclePantographs> pantographs =
                    controller->get_rail_component(RailVehicleComponentType::COMPONENT_PANTOGRAPHS);
            const int count = pantographs.is_valid() ? pantographs->get_pantograph_count() : 0;
            powered->pantographs.resize(count);
            for (int pantograph = 0; pantograph < count; ++pantograph) {
                // a pantograph without geometry samples the wire where the vehicle stands, reaching it
                if (!pantographs->get_pantograph_has_geometry(pantograph)) {
                    continue;
                }
                const bool raised = active[pantographs->get_pantograph_control(pantograph)];
                // a lowered pantograph comes down whatever the wire, nothing searched
                const double gap = raised ? static_cast<double>(_find_pantograph_wire(
                                                    p_vehicle, powered->pantographs[pantograph], pantograph,
                                                    pantographs->get_pantograph_position(pantograph), frame,
                                                    half_width)["height"]) -
                                                    pantographs->get_pantograph_height(pantograph)
                                          : Math::INF;
                pantographs->pantograph_step(pantograph, gap, raised, speed_factor, p_delta);
            }
            // the current is drawn at the collector's voltage of the step before, its short losses
            // held over
            const double assumed_voltage = power_source->get_collector_voltage();
            int collecting = 0;
            for (int pantograph = 0; pantograph < count; ++pantograph) {
                collecting += static_cast<int>(
                        active[pantographs->get_pantograph_control(pantograph)] &&
                        pantographs->get_pantograph_reaches_wire(pantograph));
            }
            // a car with no engine of its own (31WE B and C) draws nothing through its own pantographs
            const Ref<RailVehicleEngine> engine = controller->get_component(VehicleComponentType::COMPONENT_ENGINE);
            const double current = collecting > 0 && engine.is_valid() ? engine->get_current0() / collecting : 0.0;
            double fed = 0.0;
            // what each channel feeds the source: the highest of its pantographs
            float channel_voltages[2] = {0.0F, 0.0F};
            for (int pantograph = 0; pantograph < count; ++pantograph) {
                Pantograph &collector = powered->pantographs[pantograph];
                const RailVehicleEnginePowerSource::PantographSelector channel =
                        pantographs->get_pantograph_control(pantograph);
                const bool reaches_wire = pantographs->get_pantograph_reaches_wire(pantograph);
                const Vector3 position = pantographs->get_pantograph_position(pantograph);
                /* The third way a raised pantograph reads no voltage, and the only one that is
                 * not about the wire: the arm has not reached it. Reported on
                 * the transition, like the other two - from the cab all three look the same. */
                if (active[channel] && collector.touching && !reaches_wire) {
                    UtilityFunctions::push_warning(vformat(
                            "Lost contact: %s pantograph %d is not reaching the wire - %s",
                            vehicle_server->vehicle_get_id(p_vehicle), pantograph, _track_position_text(p_vehicle)));
                    // one announcement a loss: the arm short of a wire found, or no wire over it
                    emit_signal(
                            pantograph_contact_lost_signal, p_vehicle, pantograph,
                            collector.wire.is_valid() ? PANTOGRAPH_CONTACT_LOSS_NOT_REACHING
                                                      : PANTOGRAPH_CONTACT_LOSS_NO_WIRE);
                }
                collector.touching = active[channel] && reaches_wire;
                double voltage = 0.0;
                // the arms found the span this step; a pantograph without geometry searches it here
                RID wire = collector.wire;
                if (collector.touching && !pantographs->get_pantograph_has_geometry(pantograph)) {
                    wire = _find_pantograph_wire(p_vehicle, collector, pantograph, position, frame, half_width)["rid"];
                }
                // a pantograph that reads no wire has no voltage, so it comes back to one unpowered
                if (!collector.touching || !wire.is_valid() || traction == nullptr) {
                    collector.powered = false;
                } else {
                    // one that read nothing on the step before reads the wire drawing nothing, not to
                    // load its source as a short circuit, and draws from the next step on
                    if (collector.powered) {
                        voltage = traction->wire_get_voltage(wire, assumed_voltage, current);
                        traction->wire_draw_current(wire, assumed_voltage, current);
                    } else {
                        voltage = traction->wire_get_voltage(wire, assumed_voltage, 0.0);
                    }
                    /* A span overhead that carries nothing is another defect than a hole in the
                     * wiring - the network behind it has no source, or the resistance never
                     * reached it - and the two look the same from the cab, as a dead line. */
                    if (collector.powered && Math::is_zero_approx(voltage)) {
                        UtilityFunctions::push_warning(
                                vformat("Dead traction: %s has a wire under pantograph %d carrying no voltage - %s, %v",
                                        vehicle_server->vehicle_get_id(p_vehicle), pantograph,
                                        _track_position_text(p_vehicle), frame.xform(position)));
                        emit_signal(
                                pantograph_contact_lost_signal, p_vehicle, pantograph,
                                PANTOGRAPH_CONTACT_LOSS_DEAD_WIRE);
                    }
                    collector.powered = !Math::is_zero_approx(voltage);
                }
                if (Math::abs(voltage) > Math::abs(channel_voltages[channel])) {
                    channel_voltages[channel] = static_cast<float>(voltage);
                }
                fed = MAX(fed, Math::abs(voltage));
            }
            power_source->set_pantograph_wire_voltage(
                    RailVehicleEnginePowerSource::PANTOGRAPH_FIRST, channel_voltages[0]);
            power_source->set_pantograph_wire_voltage(
                    RailVehicleEnginePowerSource::PANTOGRAPH_SECOND, channel_voltages[1]);
            // a short loss keeps the last voltage (LIBMASZYNA_SPLIT_SPECS.md, 2)
            if (fed > 0.0) {
                powered->no_voltage_time = 0.0;
            } else {
                powered->no_voltage_time += p_delta;
                if (powered->no_voltage_time <= NO_VOLTAGE_HOLD) {
                    fed = power_source->get_collector_voltage();
                }
            }
            power_source->set_collector_voltage(static_cast<float>(fed));
        }
    }

    /* Reported once as it stops */
    void RailVehicleServer::vehicle_report_track_standing(const RID &p_vehicle) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        const RailVehicleController *controller = _get_controller(*placement);
        ERR_FAIL_NULL(controller);
        const RID track = placement->axles[placement->primary_axle].track;
        if (controller->get_speed() > STANDING_SPEED ||
            (placement->reported_travel == TrackServer::TRAVEL_NONE && placement->reported_track == track)) {
            return;
        }
        placement->reported_travel = TrackServer::TRAVEL_NONE;
        placement->reported_track = track;
        const Axle secondary = placement->primary_axle == AXLE_FRONT ? AXLE_REAR : AXLE_FRONT;
        const RID secondary_track = placement->axles[secondary].track;
        TrackServer *tracks = TrackServer::get_instance();
        ERR_FAIL_NULL(tracks);
        tracks->track_report_vehicle_stopped(track, p_vehicle);
        // it stands on the other axle's track as well when the axles stand on two
        if (secondary_track.is_valid() && !(secondary_track == track)) {
            tracks->track_report_vehicle_stopped(secondary_track, p_vehicle);
        }
    }

    void RailVehicleServer::vehicle_report_placement(const RID &p_vehicle) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL(placement);
        if (!placement->placement_unreported) {
            return;
        }
        placement->placement_unreported = false;
        emit_signal(vehicle_placement_changed_signal, p_vehicle);
    }

    /* Original engine: TDynamicObject::update_neighbours() (DynObj.cpp:7544) - a coupled end keeps
     * its coupled vehicle, a free end looks for the nearest vehicle on the route. */
    void RailVehicleServer::_clear_neighbour(
            RailVehicleController *p_controller, VehiclePlacement &p_placement,
            const RailVehicleController::CouplerEnd p_end) {
        if (p_placement.neighbour_cleared[p_end]) {
            return;
        }
        p_placement.neighbour_cleared[p_end] = true;
        p_controller->clear_neighbour(p_end);
    }

    void RailVehicleServer::_update_neighbours(const RID &p_vehicle, VehiclePlacement &p_placement) {
        RailVehicleController *controller = _get_controller(p_placement);
        const TrackServer *tracks = TrackServer::get_instance();
        if (controller == nullptr || tracks == nullptr) {
            return;
        }
        const double velocity = controller->get_velocity();
        const double scan_range = MAX(SCAN_RANGE_MINIMUM, Math::abs(velocity)) + SCAN_RANGE_MARGIN;
        // the track does not change between the two ends, so it is asked about once
        const bool on_track = tracks->track_exists(p_placement.axles[p_placement.primary_axle].track);
        for (const RailVehicleController::CouplerEnd end:
             {RailVehicleController::COUPLER_END_FRONT, RailVehicleController::COUPLER_END_REAR}) {
            // a coupled end is not cleared by this call: the original recomputes its coupler
            // distance on every update (DynObj.cpp:7550-7559) and CouplerForce() starts from it on
            // every step (Mover.cpp:4781) - skip it and the couplers stretch with no force
            if (controller->is_coupled(end)) {
                p_placement.neighbour_scans[end].valid = false;
                p_placement.neighbour_cleared[end] = false;
                controller->clear_neighbour(end);
                continue;
            }
            VehiclePlacement::NeighbourScan &scan = p_placement.neighbour_scans[end];
            if (!on_track) {
                scan.valid = false;
                _clear_neighbour(controller, p_placement, end);
                continue;
            }
            // nothing on the tracks the last scan went along has changed: it would find the same
            bool scan_current = scan.valid && topology_change_serial <= scan.serial;
            for (uint32_t index = 0; scan_current && index < scan.tracks.size(); ++index) {
                const uint64_t *changed = track_change_serials.getptr(scan.tracks[index]);
                scan_current = changed == nullptr || *changed <= scan.serial;
            }
            if (scan_current) {
                continue;
            }
            scan.valid = true;
            scan.serial = track_change_serial;
            RID found;
            RailVehicleController::CouplerEnd found_end = RailVehicleController::COUPLER_END_FRONT;
            double found_distance = 0.0;
            if (!_find_vehicle(
                        p_vehicle, p_placement, end, scan_range, found, found_end, found_distance, scan.tracks)) {
                _clear_neighbour(controller, p_placement, end);
                continue;
            }
            p_placement.neighbour_cleared[end] = false;
            const VehiclePlacement *other = vehicles.getptr(found);
            controller->update_neighbour(
                    end, Ref<RailVehicleController>(_get_controller(*other)), found_end, found_distance);
        }
    }

    /* Original engine: TDynamicObject::find_vehicle() (DynObj.cpp:7688) - scans the route from the
     * vehicle's primary axle towards the given end, for the primary axles of the others listed on
     * the tracks (ABuFindObject(), DynObj.cpp:1544-1640); the distance is between the two. */
    bool RailVehicleServer::_find_vehicle(
            const RID &p_vehicle, const VehiclePlacement &p_placement, const RailVehicleController::CouplerEnd p_end,
            const double p_scan_range, RID &p_found_out, RailVehicleController::CouplerEnd &p_found_end_out,
            double &p_found_distance_out, LocalVector<RID> &p_tracks_out) {
        TrackServer *tracks = TrackServer::get_instance();
        if (tracks == nullptr) {
            return false;
        }
        // server distances are rear-relative, see the step's own note on this
        const double request_sign = p_end == RailVehicleController::COUPLER_END_FRONT ? -1.0 : 1.0;
        AxleFollower cursor = p_placement.axles[p_placement.primary_axle];
        double scanned = 0.0;
        double min_along = 0.0;
        p_tracks_out.clear();

        while (scanned < p_scan_range) {
            p_tracks_out.push_back(cursor.track);
            // same conversion to the curve offset direction as in _walk_axle()
            const double movement_sign =
                    (cursor.track_direction == TrackServer::DIRECTION_NORMAL ? -1.0 : 1.0) * request_sign;
            RID found_rid;
            double found_along = INFINITY;
            for (const RID &other_rid: tracks->track_get_vehicle_list(cursor.track)) {
                const VehiclePlacement *placement = vehicles.getptr(other_rid);
                if (other_rid == p_vehicle || placement == nullptr) {
                    continue;
                }
                const AxleFollower &other = placement->axles[placement->primary_axle];
                if (other.switch_track != cursor.switch_track) {
                    continue;
                }
                const double along = (other.track_offset - cursor.track_offset) * movement_sign;
                if (along > min_along && along < found_along) {
                    found_rid = other_rid;
                    found_along = along;
                }
            }
            if (found_rid.is_valid()) {
                const VehiclePlacement *found = vehicles.getptr(found_rid);
                const double found_front_sign =
                        found->axles[found->primary_axle].track_direction == TrackServer::DIRECTION_NORMAL ? 1.0 : -1.0;
                p_found_out = found_rid;
                p_found_end_out = Math::is_equal_approx(found_front_sign, -movement_sign)
                                          ? RailVehicleController::COUPLER_END_FRONT
                                          : RailVehicleController::COUPLER_END_REAR;
                p_found_distance_out = scanned + found_along;
                return true;
            }

            const double length = tracks->track_get_length(cursor.track, cursor.switch_track);
            const double distance_to_endpoint =
                    movement_sign > 0.0 ? length - cursor.track_offset : cursor.track_offset;
            const RID previous_track = cursor.track;
            _walk_axle(cursor, request_sign * (distance_to_endpoint + SCAN_ENDPOINT_EPSILON), false, nullptr);
            if (cursor.track == previous_track) {
                return false;
            }
            scanned += distance_to_endpoint + SCAN_ENDPOINT_EPSILON;
            // a vehicle standing right at the entry point is still ahead
            min_along = -SCAN_ENDPOINT_EPSILON;
        }
        return false;
    }

    RID RailVehicleServer::vehicle_add_cabin(const RID &p_vehicle, const RailVehicleCabinKind::Kind p_kind) {
        VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL_V(placement, RID());
        ERR_FAIL_NULL_V(vehicle_server, RID());
        ERR_FAIL_COND_V_MSG(
                vehicle_get_cabin(p_vehicle, p_kind).is_valid(), RID(), "The vehicle has that cabin already");
        const RID cabin = vehicle_server->cabin_create();
        vehicle_server->vehicle_cabin_attach(p_vehicle, cabin);
        placement->cabin_kinds.insert(cabin, p_kind);
        return cabin;
    }

    RID RailVehicleServer::vehicle_get_cabin(const RID &p_vehicle, const RailVehicleCabinKind::Kind p_kind) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        if (placement == nullptr) {
            return RID();
        }
        for (const KeyValue<RID, RailVehicleCabinKind::Kind> &entry: placement->cabin_kinds) {
            if (entry.value == p_kind) {
                return entry.key;
            }
        }
        return RID();
    }

    RailVehicleCabinKind::Kind RailVehicleServer::cabin_get_kind(const RID &p_cabin) const {
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL_V(vehicle_server, RailVehicleCabinKind::RAIL_VEHICLE_CABIN_NONE);
        const VehiclePlacement *placement = vehicles.getptr(vehicle_server->cabin_get_vehicle(p_cabin));
        const RailVehicleCabinKind::Kind *kind =
                placement != nullptr ? placement->cabin_kinds.getptr(p_cabin) : nullptr;
        return kind != nullptr ? *kind : RailVehicleCabinKind::RAIL_VEHICLE_CABIN_NONE;
    }

    /* The original has one driver to a vehicle; with more, the vehicle keeps answering to the one
     * it has while that one drives it - a driver sitting down in another cab takes nothing over -
     * and when it is gone, to the driver of the cab switched on, else the first of its cabins */
    RID RailVehicleServer::_find_driver(const RID &p_vehicle) const {
        const VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL_V(vehicle_server, RID());
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        ERR_FAIL_NULL_V(placement, RID());
        if (placement->driver.is_valid() && vehicle_server->person_get_vehicle(placement->driver) == p_vehicle &&
            vehicle_server->person_get_role(placement->driver) == VehiclePersonRole::VEHICLE_PERSON_ROLE_DRIVER) {
            return placement->driver;
        }
        const TypedArray<VehiclePerson> drivers =
                vehicle_server->vehicle_list_persons(p_vehicle, VehiclePersonRole::VEHICLE_PERSON_ROLE_DRIVER);
        if (drivers.is_empty()) {
            return RID();
        }
        const RailVehicleController *controller = _get_controller(*placement);
        const RailVehicleCabinKind::Kind active = controller != nullptr ? controller->get_active_cabin_kind()
                                                                        : RailVehicleCabinKind::RAIL_VEHICLE_CABIN_NONE;
        if (active != RailVehicleCabinKind::RAIL_VEHICLE_CABIN_NONE) {
            for (int index = 0; index < drivers.size(); ++index) {
                const Ref<VehiclePerson> driver = drivers[index];
                if (cabin_get_kind(driver->get_cabin()) == active) {
                    return driver->get_person();
                }
            }
        }
        return Ref<VehiclePerson>(drivers[0])->get_person();
    }

    /* Decided again on every change of the occupancy (_update_driver_cabin()), and answered from
     * what was decided */
    RID RailVehicleServer::vehicle_get_driver_cabin(const RID &p_vehicle) const {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        return placement != nullptr ? placement->driver_cabin : RID();
    }

    RID RailVehicleServer::vehicle_get_leading_cabin(const RID &p_vehicle) {
        const VehiclePlacement *placement = vehicles.getptr(p_vehicle);
        const RailVehicleController *controller = placement != nullptr ? _get_controller(*placement) : nullptr;
        const double velocity = controller != nullptr ? controller->get_velocity() : 0.0;
        const VehicleController::Direction direction =
                controller != nullptr ? controller->get_direction() : VehicleController::DIRECTION_NEUTRAL;
        // the mover's V > 0 moves the vehicle towards its front; standing, the reverser says where to
        const bool rearwards =
                velocity < 0.0 || (velocity == 0.0 && direction == VehicleController::DIRECTION_BACKWARD);
        const RID front = vehicle_get_cabin(p_vehicle, RailVehicleCabinKind::RAIL_VEHICLE_CABIN_FRONT);
        const RID rear = vehicle_get_cabin(p_vehicle, RailVehicleCabinKind::RAIL_VEHICLE_CABIN_REAR);
        RID facing = rearwards ? rear : front;
        if (facing.is_valid()) {
            return facing;
        }
        const RID other_end = rearwards ? front : rear;
        return other_end.is_valid() ? other_end
                                    : vehicle_get_cabin(p_vehicle, RailVehicleCabinKind::RAIL_VEHICLE_CABIN_MACHINE);
    }

    RID RailVehicleServer::_vehicle_find_cabin(
            const RID &p_vehicle, const std::initializer_list<RailVehicleCabinKind::Kind> p_kinds) const {
        for (const RailVehicleCabinKind::Kind kind: p_kinds) {
            if (const RID cabin = vehicle_get_cabin(p_vehicle, kind); cabin.is_valid()) {
                return cabin;
            }
        }
        return RID();
    }

    Error RailVehicleServer::person_change_cabin(const RID &p_person, const CabinChange p_direction) {
        VehicleServer *vehicle_server = VehicleServer::get_instance();
        ERR_FAIL_NULL_V(vehicle_server, ERR_UNAVAILABLE);
        const RID cabin = vehicle_server->person_get_cabin(p_person);
        const RID vehicle = vehicle_server->cabin_get_vehicle(cabin);
        const VehiclePlacement *placement = vehicles.getptr(vehicle);
        ERR_FAIL_NULL_V(placement, ERR_DOES_NOT_EXIST);
        const RailVehicleController *controller = _get_controller(*placement);
        const bool forward = p_direction == CABIN_CHANGE_FORWARD;
        const bool driver = placement->driver == p_person;
        // over to the next cabin of the vehicle - REAR, MACHINE, FRONT from the rear to the front; a
        // position without a cabin is passed by, where the original stops on it (Train.cpp:10346)
        const RailVehicleCabinKind::Kind kind = cabin_get_kind(cabin);
        RID target;
        if (kind == RailVehicleCabinKind::RAIL_VEHICLE_CABIN_REAR) {
            target = forward ? _vehicle_find_cabin(
                                       vehicle, {RailVehicleCabinKind::RAIL_VEHICLE_CABIN_MACHINE,
                                                 RailVehicleCabinKind::RAIL_VEHICLE_CABIN_FRONT})
                             : RID();
        } else if (kind == RailVehicleCabinKind::RAIL_VEHICLE_CABIN_MACHINE) {
            target = vehicle_get_cabin(
                    vehicle, forward ? RailVehicleCabinKind::RAIL_VEHICLE_CABIN_FRONT
                                     : RailVehicleCabinKind::RAIL_VEHICLE_CABIN_REAR);
        } else if (kind == RailVehicleCabinKind::RAIL_VEHICLE_CABIN_FRONT) {
            target = forward ? RID()
                             : _vehicle_find_cabin(
                                       vehicle, {RailVehicleCabinKind::RAIL_VEHICLE_CABIN_MACHINE,
                                                 RailVehicleCabinKind::RAIL_VEHICLE_CABIN_REAR});
        }
        if (target.is_valid()) {
            if (driver) {
                vehicle_server->vehicle_send_command(vehicle, "cab_deactivation_auto");
            }
            const Error moved = vehicle_server->cabin_person_move(target, p_person);
            if (driver) {
                vehicle_server->vehicle_send_command(vehicle, "cab_controls_reset");
                vehicle_server->vehicle_send_command(vehicle, "cab_activation_auto");
            }
            return moved;
        }
        // out of the vehicle's end through the gangways, on to the first vehicle with a cabin - the
        // original enters the neighbour by the cab facing it whether it has one or not
        // (Train.cpp:8301-8306)
        const RailVehicleController *current = controller;
        RailVehicleController::CouplerEnd end =
                forward ? RailVehicleController::COUPLER_END_FRONT : RailVehicleController::COUPLER_END_REAR;
        while (current != nullptr && !target.is_valid() &&
               current->is_coupled_by(end, RailVehicleController::COUPLING_FLAG_GANGWAY)) {
            const RailVehicleController::CouplerEnd entered = current->get_coupled_end(end);
            current = current->get_coupled_controller(end).ptr();
            if (current == controller) {
                break;
            }
            target = entered == RailVehicleController::COUPLER_END_FRONT
                             ? _vehicle_find_cabin(
                                       current->get_rid(), {RailVehicleCabinKind::RAIL_VEHICLE_CABIN_FRONT,
                                                            RailVehicleCabinKind::RAIL_VEHICLE_CABIN_MACHINE,
                                                            RailVehicleCabinKind::RAIL_VEHICLE_CABIN_REAR})
                             : _vehicle_find_cabin(
                                       current->get_rid(), {RailVehicleCabinKind::RAIL_VEHICLE_CABIN_REAR,
                                                            RailVehicleCabinKind::RAIL_VEHICLE_CABIN_MACHINE,
                                                            RailVehicleCabinKind::RAIL_VEHICLE_CABIN_FRONT});
            end = RailVehicleController::opposite_end(entered);
        }
        if (!target.is_valid()) {
            return ERR_UNAVAILABLE;
        }
        const RID target_vehicle = vehicle_server->cabin_get_vehicle(target);
        if (driver) {
            // whoever drove the vehicle rides along: there is one driver to a trainset's cab
            // (TController::MoveTo(), Driver.cpp:5866-5880)
            const TypedArray<VehiclePerson> drivers =
                    vehicle_server->vehicle_list_persons(target_vehicle, VehiclePersonRole::VEHICLE_PERSON_ROLE_DRIVER);
            for (int index = 0; index < drivers.size(); ++index) {
                const Ref<VehiclePerson> other = drivers[index];
                vehicle_server->cabin_person_change_role(
                        other->get_cabin(), other->get_person(), VehiclePersonRole::VEHICLE_PERSON_ROLE_OBSERVER);
            }
            vehicle_server->vehicle_send_command(vehicle, "cabin_leave");
        }
        const Error moved = vehicle_server->cabin_person_move(target, p_person);
        if (driver) {
            vehicle_server->vehicle_send_command(target_vehicle, "cabin_enter");
        }
        return moved;
    }

} // namespace godot
