#pragma once
#include "vehicles/base/VehicleComponentType.hpp"
#include "vehicles/base/VehiclePerson.hpp"
#include "vehicles/base/VehiclePersonRole.hpp"
#include "vehicles/rail/RailVehicleCabinKind.hpp"
#include "vehicles/rail/RailVehicleController.hpp"
#include "vehicles/rail/RailVehicleDoors.hpp"
#include "vehicles/rail/RailVehicleEnginePowerSource.hpp"
#include "vehicles/rail/RailVehicleLighting.hpp"
#include "vehicles/rail/RailVehicleLoad.hpp"
#include "vehicles/rail/RailVehicleRadio.hpp"
#include "vehicles/rail/RailVehicleWheels.hpp"

#include "RailVehicleNeighbour.hpp"
#include "tracks/TrackServer.hpp"
#include "utils/RIDHash.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/object.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/hash_set.hpp>
#include <godot_cpp/templates/local_vector.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/transform3d.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <initializer_list>

namespace godot {
    class RailVehicleTrainsetClassifier;

    class VehicleComponent;
    class VehicleController;

    /* Where a rail vehicle is: which track it occupies, how far along it, which way round, and
     * which branch of a switch. Movement along the route, crossing endpoints, forcing switch
     * blades and the resulting world transform all live here.
     *
     * What the vehicle *does* - forces, integration, couplers - belongs to its VehicleController
     * and the simulation behind it. The vehicle itself - its handle, name, commands and
     * components - is VehicleServer's; this server takes a vehicle created there
     * (vehicle_attach()), moves it and ties it to the tracks, the traction wires and the other
     * servers. The step itself is the implementation's (MaszynaMoverVehicleServer), which calls
     * the per-vehicle rail operations below in its phases.
     *
     * Ported from addons/libreloaded/servers/rail_vehicle_physics_server.gd. */
    class RailVehicleServer : public Object {
            GDCLASS(RailVehicleServer, Object)

        public:
            /* Which way a cab change goes: forward towards the front of the vehicle the person is
             * in (cabchangeforward, Train.cpp:8291), backward towards its rear */
            enum CabinChange { CABIN_CHANGE_FORWARD, CABIN_CHANGE_BACKWARD };
            /* What a trainset carries, by its cars (the vehicles without power): passengers, goods
             * or both; none for a vehicle without cars coupled to it */
            enum TrainsetType {
                TRAINSET_TYPE_NONE,
                TRAINSET_TYPE_PASSENGER,
                TRAINSET_TYPE_CARGO,
                TRAINSET_TYPE_MIXED,
            };
            /* Why a raised pantograph lost its line voltage: its arm does not reach the wire found,
             * there is no wire over it, or the wire over it carries nothing */
            enum PantographContactLoss {
                PANTOGRAPH_CONTACT_LOSS_NOT_REACHING,
                PANTOGRAPH_CONTACT_LOSS_NO_WIRE,
                PANTOGRAPH_CONTACT_LOSS_DEAD_WIRE,
            };

            static RailVehicleServer *get_instance() {
                return singleton;
            }
            ~RailVehicleServer() override;

        private:
            /// The one instance, as the engine's servers keep theirs (RenderingServer::singleton):
            /// set by the constructor, cleared by the destructor
            static inline RailVehicleServer *singleton = nullptr;

            /* Distance the neighbour scan steps past a track endpoint to enter the next track */
            static constexpr double SCAN_ENDPOINT_EPSILON = 0.001;
            /* 10 m is about 140 km/h at 4 fps, plus a safety margin (DynObj.cpp:7160) */
            static constexpr double SCAN_RANGE_MINIMUM = 10.0;
            static constexpr double SCAN_RANGE_MARGIN = 40.0;
            /* A vehicle moved along the track by more or less than requested (m) */
            static constexpr double DIAGNOSTICS_MOVE_TOLERANCE = 0.001;
            /* Movement below this is not worth walking the route for (m) */
            static constexpr double MOVEMENT_EPSILON = 0.0001;
            /* Below this speed (km/h) a vehicle stands on its track */
            static constexpr double STANDING_SPEED = 0.01;
            /* Above this power a vehicle drives itself - a locomotive, a powered car (Power > 1.0,
             * DynObj.cpp:7793) */
            static constexpr double POWERED_MIN = 1.0;
            /* How far ahead and behind the transform samples the curve to find its heading (m) */
            static constexpr double HEADING_SAMPLE_DISTANCE = 0.1;
            /* Below it the sampled heading is no direction at all */
            static constexpr double HEADING_MIN_LENGTH_SQUARED = 0.000001;
            /* Above it the heading is too close to vertical to build the basis on the up axis */
            static constexpr double UP_PARALLEL_DOT_LIMIT = 0.999;
            /* Beyond this the track is straight as far as the running shape is concerned (m) */
            static constexpr double CURVE_RADIUS_LIMIT = 15000.0;
            /* ts.R = -0.5 * BDist / sin(dYaw * 0.5) (DynObj.cpp:3158): the chord of half the pivot
             * spacing over the sine of half the angle between the axles */
            static constexpr double CURVE_RADIUS_HALF_FACTOR = 0.5;

            /* A vehicle stands on two axles, whatever its wheels: the original fixes iNumAxles = 2
             * (DynObj.cpp:2497) - the choice of four by NAxles above it is commented out (:2495),
             * so its four-axle branch (:2513-2518) never runs. Those two are the outermost points
             * the vehicle runs on (TTrackFollower Axle0, Axle1): they are its position, every
             * track it is on, what an isolated section counts (two per vehicle, `:inc` and `:dec`
             * twice), and the body is hung between them. */
            enum Axle {
                /* Axle0, towards the front coupler (coupler 0) */
                AXLE_FRONT,
                /* Axle1, towards the rear coupler (coupler 1) */
                AXLE_REAR,
                AXLE_COUNT,
            };
            /* Which side of the centre an axle stands, in this server's distances - they count
             * towards the rear (vehicle_process_movement()), so the front axle is at minus half the
             * axle distance (Axle0.Move(+fAxleDistHalf), Axle1.Move(-fAxleDistHalf),
             * DynObj.cpp:2510-2512, counted towards the front) */
            static constexpr double AXLE_SIDES[AXLE_COUNT] = {-1.0, 1.0};
            /* The axles stand symmetrically about the centre (fAxleDistHalf, DynObj.cpp:2503) */
            static constexpr double AXLE_HALF_DISTANCE_FACTOR = 0.5;
            /* The axle distance is kept this far [m] from zero, so the vector between the axles can
             * be computed, and from the vehicle's length, so the axles never stand beyond the
             * buffers (DynObj.cpp:2499-2502) */
            static constexpr double AXLE_DISTANCE_MARGIN = 0.2;
            /* The body's centre is midway between the outer axles (vPosition, DynObj.cpp:2673) */
            static constexpr double AXLE_MIDPOINT_FACTOR = 0.5;
            /* Roll() sums both axles' cant; the body leans by their mean (DynObj.cpp:2690, 3167) */
            static constexpr double AXLE_ROLL_MEAN_FACTOR = 0.5;
            /* Above this speed [km/h] the primary axle may change - not on a standing vehicle that
             * only shakes (DynObj.cpp:2648-2650) */
            static constexpr double PRIMARY_AXLE_SWITCH_SPEED = 2.0;

            /* How far outside the slider the guide horn still catches a wire (DynObj.cpp:81,
             * fWidthExtra). Without it a pantograph drops the wire wherever it swings sideways -
             * at a span junction, over a switch, or on the zigzag - and the vehicle reads a real
             * loss of voltage where the original keeps contact. */
            static constexpr double PANTOGRAPH_HORN_WIDTH = 0.381;
            /* The arm's rise per bar and second (LIBMASZYNA_SPLIT_SPECS.md, 1); the rest of the arms'
             * motion is the pantographs' own (RailVehiclePantographs) */
            static constexpr double PANTOGRAPH_RAISE_RATE = 0.015;
            /* A loss of the wire's voltage no longer than this [s] keeps the last one - the arm
             * catching up with the wire, an insulator at speed - so the line breaker does not trip
             * on it (LIBMASZYNA_SPLIT_SPECS.md, 2) */
            static constexpr double NO_VOLTAGE_HOLD = 0.2;

            /* What the server keeps of a pantograph of the vehicle (RailVehiclePantographs, by its
             * index): the span it is on, followed along the chain (DynObj.cpp:8742-8770), and what
             * was last reported of it */
            struct Pantograph {
                    RID wire;
                    bool touching = false;
                    bool powered = false;
            };

            /* One axle on the route (TTrackFollower): which track it is on, how far along it, which
             * way round and on which branch of a switch */
            struct AxleFollower {
                    RID track;
                    double track_offset = 0.0;
                    TrackServer::Direction track_direction = TrackServer::DIRECTION_NORMAL;
                    TrackServer::SwitchTrack switch_track = TrackServer::TRACK_COMMON;
                    /* Whether `track` is a switch - a track never turns into one, so it is asked
                     * when the axle changes track rather than on every step */
                    bool track_is_switch = false;
                    /* Which way the last movement went along `track`: towards its end (+1) or its
                     * start (-1) */
                    double travel_sign = 0.0;
                    /* The last move ran into an end of track nothing is connected to - past it are
                     * no rails (TTrack::NullCreate(), Track.cpp:226-262: dtrack_norail) */
                    bool beyond_track_end = false;
            };
            /* An axle went from one track onto the next during a walk, travelling that way along
             * the new one */
            struct TrackCrossing {
                    RID left;
                    RID entered;
                    double travel_sign = 0.0;
            };

            /* Where one vehicle sits on the route. */
            struct VehiclePlacement {
                    /* The controller this server steps and relays the rail events of - the one
                     * VehicleServer drives the vehicle with, taken again when that changes
                     * (vehicle_controller_changed). Held, not looked up by its id: the lookup and
                     * the cast cross into the engine, and the step asks for it per axle. */
                    Ref<RailVehicleController> controller;
                    /* What the scenery placed the rail vehicle with - its type and its load -
                     * handed to every controller bound to it before its simulation starts */
                    String type_name;
                    String load_name;
                    double load_amount = 0.0;
                    /* Where the vehicle is to go (vehicle_set_destination()): a StationServer
                     * station and a track of it, RID() for none */
                    RID destination_station;
                    RID destination_track;
                    /* The vehicle's position: its two axles. Each is counted on its track by
                     * TrackServer for as long as it is placed. */
                    AxleFollower axles[AXLE_COUNT];
                    /* The axle the vehicle is listed on its track by and the track events are fired
                     * by (iAxleFirst) - the front one at first (DynObj.cpp:1909) */
                    Axle primary_axle = AXLE_FRONT;
                    /* fAxleDist: the larger of the pivot and the axle spacing, within the margins -
                     * taken when the vehicle is placed, as the original takes it once (DynObj.cpp:2499) */
                    double axle_distance = 0.0;
                    /* BDist, the wheels' bogie pivot spacing the curve radius is measured over
                     * (_place_body()) - taken with the axle distance, from the same component */
                    double bogie_pivot_spacing = 0.0;
                    /* The listed track and the travel along it last reported to TrackServer -
                     * it stood there, or went that way */
                    RID reported_track;
                    TrackServer::TravelDirection reported_travel = TrackServer::TRAVEL_NONE;
                    /* Moved since its position was last announced (once a frame), and since the
                     * simulated vehicle's location was last set (every sub-step) */
                    bool moved = true;
                    bool location_stale = true;
                    /* Moved since vehicle_placement_changed last said so */
                    bool placement_unreported = true;
                    /* The vehicle's radio component whose signals are relayed, and its radio in
                     * RadioServer */
                    ObjectID radio_component_id;
                    RID radio;
                    /* The running shape handed to the physics with the body: radius [m] and cant
                     * [rad] (ts.R, ts.dHrail) */
                    Vector2 track_curve;
                    /* Per end: the neighbour was already reported as none, so reporting it again
                     * says nothing */
                    bool neighbour_cleared[2] = {false, false};
                    /* Per end: the tracks the last neighbour scan went along and the change serial
                     * it was made at. While none of them changed since, the scan would find the
                     * same and is not repeated - a parked vehicle among parked ones scans nothing. */
                    struct NeighbourScan {
                            LocalVector<RID> tracks;
                            uint64_t serial = 0;
                            bool valid = false;
                    };
                    NeighbourScan neighbour_scans[2];
                    /* One a pantograph of its RailVehiclePantographs */
                    LocalVector<Pantograph> pantographs;
                    /* How long the pantographs have fed no voltage [s] (NoVoltTime) */
                    double no_voltage_time = 0.0;
                    /* What each of its VehicleServer cabins is, in the railway's words */
                    RIDMap<RailVehicleCabinKind::Kind> cabin_kinds;
                    /* The person the vehicle answers to - kept while it drives it, whoever else
                     * sits down to drive */
                    RID driver;
                    /* That person's cabin, last announced */
                    RID driver_cabin;
            };

            RIDMap<VehiclePlacement> vehicles;

            /* A scenery's trainset (deserialize_trainset(), simulationstateserializer.cpp): its
             * vehicles in order, standing one after another from its front on its track */
            struct TrainsetMember {
                    RID vehicle;
                    TrackServer::Direction direction = TrackServer::DIRECTION_NORMAL;
                    /* How far it stands behind the one before it [m] - the `offset` of its `dynamic` */
                    double gap = 0.0;
                    /* How it couples to the next vehicle - from the `couplingdata` of its `dynamic` */
                    RailVehicleController::CouplingMode coupling_mode = RailVehicleController::COUPLING_MODE_NONE;
            };
            struct Trainset {
                    /* The scenery's name of it (`trainset <name>`); empty for one that has none */
                    String name;
                    /* What the scenario says the train is to do, and whether it offers the
                     * trainset to the player */
                    String description;
                    bool player_drivable = true;
                    /* How it is placed (trainset_place()): where its front stands and its vehicles
                     * one after another */
                    RID track;
                    double offset = 0.0;
                    Vector<TrainsetMember> members;
                    /* Asked to stand while a vehicle of it had no simulation yet: it stands once it has */
                    bool placement_pending = false;
                    /* Its vehicles now, coupled one to the next, from its head to its end */
                    Vector<RID> vehicles;
                    /* Its head (trainset_get_head()) and its type, recomputed with its vehicles
                     * (_update_trainset()) */
                    RID head;
                    TrainsetType type = TRAINSET_TYPE_NONE;
                    /* The length of its vehicles end to end [m], recomputed with its vehicles
                     * (_update_trainset()) - not on a read */
                    double length = 0.0;
                    /* Which way each of its vehicles faces: true where its front faces the
                     * trainset's end rather than its head (vehicle_is_reversed_in_trainset()). Kept
                     * as it was until _update_trainset() works it out again - the way the trainset
                     * faced, which decides the head on a tie */
                    RIDMap<bool> reversed;
                    /* Its vehicle that last took command (_trainset_follow_command()) - the head
                     * while it commands at an end */
                    RID commanding;
                    /* Made by this server of vehicles uncoupled - it ends with its last vehicle;
                     * one of trainset_create() lives until it is freed */
                    bool made_by_server = false;
            };
            RIDMap<Trainset> trainsets;
            /* The trainset each placed vehicle is in */
            RIDMap<RID> vehicle_trainsets;
            /* trainset_place() couples its vehicles: their trainset is set once they all are */
            bool placing_trainset = false;
            /* The vehicles coupled to p_vehicle by couplers, itself among them, end to end */
            Vector<RID> _coupled_vehicles(const RID &p_vehicle) const;
            /* Of the vehicles, how many are locomotives and how many are driven (a driver in them) */
            int _count_locomotives(const Vector<RID> &p_vehicles) const;
            int _count_driven(const Vector<RID> &p_vehicles) const;
            /* Whether of two parts the first one is the one that stays - keeps the trainset's RID:
             * the one with a locomotive, then the one driven, then the larger, then the front one */
            bool _stays(const Vector<RID> &p_part, const Vector<RID> &p_other, bool p_part_in_front) const;
            /* p_vehicle's trainset made the vehicles coupled to it now: split off, joined, made */
            void _regroup(const RID &p_vehicle);
            /* A trainset of this server's of the vehicles, facing the way p_faced says they faced
             * (a split-off part keeps its former trainset's way) */
            RID _make_trainset(const Vector<RID> &p_vehicles, const RIDMap<bool> &p_faced);
            void _set_trainset_vehicles(const RID &p_trainset, const Vector<RID> &p_vehicles);
            /* The vehicle is in no trainset any more; a trainset of this server's ends with it */
            void _leave_trainset(const RID &p_vehicle);
            /* The trainset worked out anew from its vehicles: their order from the head, which way
             * each faces, the head and the type. The head is always an end vehicle: the one that
             * last took command, while it commands at an end; else the one end vehicle in command;
             * else the one end vehicle with a driving cab; else the end nearer a vehicle with a
             * driving cab inside; else the way the trainset faced (Trainset::reversed) */
            void _update_trainset(const RID &p_trainset);
            /* The vehicle's command changed - a driver sat down in it or left it, its cab in command
             * is another: while it commands it is its trainset's commanding vehicle, and the
             * trainset is worked out anew. Connected to the controller's active_cabin_changed. */
            void _trainset_follow_command(const RID &p_vehicle);
            /* A vehicle with a driving cab whose cab a driver occupies or is in command */
            bool _is_in_command(const RID &p_vehicle) const;
            Ref<RailVehicleTrainsetClassifier> classifier;
            void _on_vehicle_configured(const RID &p_vehicle);
            void _on_vehicle_config_changed(const RID &p_vehicle);
            bool diagnostics = false;
            /// The diagnostics follow their setting
            void _on_project_settings_changed();
            /* Counts every change a neighbour scan depends on; each track keeps the count of its
             * last change - a vehicle moving on it, entering or leaving it, its switch set - and a
             * change of the track network as a whole stales every scan */
            uint64_t track_change_serial = 0;
            uint64_t topology_change_serial = 0;
            RIDMap<uint64_t> track_change_serials;
            void _track_changed(const RID &p_track);
            void _on_topology_changed();
            void _on_switch_active_track_changed(const RID &p_switch, int p_active_track);
            /* A track changed its shape under the vehicles on it (a turntable turning): each placed
             * again where its axles stand on it */
            void _on_track_curves_changed(const RID &p_track);

            RailVehicleController *_get_controller(const VehiclePlacement &p_placement) const;
            /* Whether p_answers(doors, side) holds for a vehicle of the trainset, p_side being the
             * side towards its head - swapped for a vehicle standing the other way round
             * (TController's consist state, Driver.cpp:6093-6106) */
            template<typename Answers>
            bool
            _trainset_any_doors(const RID &p_trainset, RailVehicleController::Side p_side, Answers p_answers) const;
            /* The vehicle's coupler commands are this server's operations under its handle */
            void _on_coupler_connect_command(int64_t p_end, const RID &p_vehicle);
            void _on_coupler_disconnect_command(int64_t p_end, const RID &p_vehicle);
            bool _on_coupler_adapter_attach_command(int64_t p_end, const RID &p_vehicle);
            bool _on_coupler_adapter_remove_command(int64_t p_end, const RID &p_vehicle);
            /* The controller's rail events, relayed under the handle, so whoever follows a vehicle
             * never holds its controller - connected when the vehicle is attached or VehicleServer
             * gives it another controller, disconnected when it is replaced or detached */
            void _connect_relays(const RID &p_vehicle, const VehiclePlacement &p_placement);
            void _disconnect_relays(const RID &p_vehicle, const VehiclePlacement &p_placement);
            void _on_vehicle_controller_changed(const RID &p_vehicle);
            /* The vehicle's radio, wired once its components are configured: a radio of RadioServer
             * for as long as the vehicle has it, what it sends is transmitted from it, and what it
             * hears is handed down to it */
            void _connect_radio(const RID &p_vehicle, VehiclePlacement &p_placement);
            void _disconnect_radio(const RID &p_vehicle, VehiclePlacement &p_placement);
            void _on_vehicle_radio_stop_sent(const RID &p_vehicle);
            void _on_vehicle_radio_call_sent(int64_t p_call, const RID &p_vehicle);
            void _on_vehicle_radio_received(
                    int64_t p_kind, int64_t p_channel, const Variant &p_payload, const Vector3 &p_position,
                    const RID &p_vehicle);
            Ref<RailVehicleRadio> _get_radio(const VehiclePlacement &p_placement) const;
            /* Who sits where changed in a cabin: the vehicle's controller is handed the kind of
             * cabin its driver sits in, and a vehicle somebody now drives wakes */
            void _on_cabin_person_entered(const RID &p_cabin, const RID &p_person, VehiclePersonRole::Role p_role);
            void _on_cabin_person_left(const RID &p_cabin, const RID &p_person);
            void _on_cabin_person_role_changed(const RID &p_cabin, const RID &p_person, VehiclePersonRole::Role p_role);
            void _on_cabin_person_moved(const RID &p_cabin, const RID &p_person, const RID &p_previous);
            void _on_vehicle_cabin_detached(const RID &p_vehicle, const RID &p_cabin);
            /* The driver's cabin decided again after the occupancy changed: kept, handed to the
             * controller and announced when it is another one */
            void _update_driver_cabin(const RID &p_vehicle);
            void _hand_driver_cabin_kind(const RID &p_vehicle);
            RID _find_driver(const RID &p_vehicle) const;
            /* The first cabin of p_vehicle in p_kinds' order, RID() with none */
            RID
            _vehicle_find_cabin(const RID &p_vehicle, std::initializer_list<RailVehicleCabinKind::Kind> p_kinds) const;
            void _on_vehicle_trainset_changed(const RID &p_vehicle);
            void _on_vehicle_derailed(int64_t p_cause, const RID &p_vehicle);
            void _on_vehicle_coupler_attached(int64_t p_flag, const RID &p_vehicle);
            void _on_vehicle_coupler_detached(int64_t p_flag, const RID &p_vehicle);
            void _on_vehicle_coupler_adapter_attached(int64_t p_end, const RID &p_vehicle);
            void _on_vehicle_coupler_adapter_removed(int64_t p_end, const RID &p_vehicle);
            void _on_load_add_command(double p_amount, int p_side, const RID &p_vehicle);
            void _on_load_remove_command(double p_amount, int p_side, const RID &p_vehicle);
            RailVehicleLoad *_get_load(const RID &p_vehicle) const;
            /* Walks one axle p_distance along the route (TTrackFollower::Move()), the tracks it
             * crosses into p_crossings when given; the distance actually walked */
            double _walk_axle(
                    AxleFollower &p_axle, double p_distance, bool p_force_switch_state,
                    LocalVector<TrackCrossing> *p_crossings);
            /* Stands the vehicle's axles about the centre, each on the track it reaches (Init and
             * Move(false), DynObj.cpp:2509-2512) - counted there and nowhere on the way, with the
             * vehicle listed by its primary axle; then its body */
            void _place_axles(const RID &p_vehicle, const AxleFollower &p_centre);
            /* The vehicle's centre on the route: half the axle distance in front of its rear axle */
            AxleFollower _vehicle_centre(const VehiclePlacement &p_placement);
            /* Moves the vehicle p_distance along the route, its leading axle first
             * (TDynamicObject::Move(), DynObj.cpp:2645-2670), reporting every track an axle
             * crosses */
            void _move_vehicle(const RID &p_vehicle, double p_distance);
            /* One vehicle moved p_distance towards its rear outside its simulation, and announced */
            void _move_vehicle_alone(const RID &p_vehicle, double p_distance);
            /* An axle's crossings to TrackServer and, for the primary axle, to the track signals */
            void _report_crossings(const RID &p_vehicle, Axle p_axle, const LocalVector<TrackCrossing> &p_crossings);
            /* Where the vehicle's body is, for the axles as they now are: into the placement and
             * to its controller */
            void _place_body(const RID &p_vehicle, VehiclePlacement &p_placement);
            /* Where an axle stands on its track (no rail height) and the track's forward there,
             * sampled as the axle's transform is built from them; false without the track */
            bool _axle_track_frame(const AxleFollower &p_axle, Vector3 &p_r_point, Vector3 &p_r_forward) const;
            /* An axle's origin and heading as its transform has them (the rail height up, -Z of
             * its basis), without building that basis - what the step needs of an axle */
            void _axle_origin_heading(const AxleFollower &p_axle, Vector3 &p_r_origin, Vector3 &p_r_heading) const;
            /* An axle's whole transform, the cant and the reversal turned in - made when a bogie is
             * read (bogie_get_transform()), not on every step: the original turns its
             * bogie models by the axles (DynObj.cpp:1508-1519) */
            Transform3D _axle_transform(const AxleFollower &p_axle) const;
            /* The track's cant under the axle [deg], signed for the way the axle stands on it */
            double _axle_roll(const AxleFollower &p_axle) const;
            bool _motion_connection(
                    const RID &p_track, int p_endpoint_index, bool p_force_switch_state, RID &p_track_out,
                    int &p_endpoint_out);
            void _check_movement(const AxleFollower &p_axle, const Vector3 &p_start, double p_moved) const;
            void _clear_neighbour(
                    RailVehicleController *p_controller, VehiclePlacement &p_placement,
                    RailVehicleController::CouplerEnd p_end);
            void _update_neighbours(const RID &p_vehicle, VehiclePlacement &p_placement);
            bool _find_vehicle(
                    const RID &p_vehicle, const VehiclePlacement &p_placement, RailVehicleController::CouplerEnd p_end,
                    double p_scan_range, RID &p_found_out, RailVehicleController::CouplerEnd &p_found_end_out,
                    double &p_found_distance_out, LocalVector<RID> &p_tracks_out);
            /* Where the vehicle is, in the terms a scenery is written in - for the pantographs'
             * warnings, which a world position alone does not tie to the .scn */
            String _track_position_text(const RID &p_vehicle) const;
            /* The span over the pantograph's slider: the one it was on followed along the chain,
             * else searched for; {"rid", "height"} as TractionServer answers */
            Dictionary _find_pantograph_wire(
                    const RID &p_vehicle, Pantograph &p_pantograph, int p_index, const Vector3 &p_position,
                    const Transform3D &p_frame, double p_half_width);

        public:
            /// Reports physics inconsistencies with push_error (see _check_movement) - an
            /// implementation's own checks follow it too
            static constexpr const char *DIAGNOSTICS_SETTING = "reloaded/debug/physics_diagnostics";
            static constexpr bool DIAGNOSTICS_DEFAULT = false;

            /// Registers its project settings with their defaults and hints as the library starts
            /// (initialize_libreloaded_module(), ReloadedProjectSetting)
            static void project_settings_register();

            /* The channels of the model format the vehicles' lights shine on
             * (VehicleServer.light_channel_set_level()): a lamp's by its end and its kind
             * (headlight.front.left.level), the passengers' compartments' (interior.level) and the
             * cab light of a cab at an end (cab.front.level) - none for a cab of no end */
            StringName
            lamp_get_channel(RailVehicleLighting::LightEnd p_end, RailVehicleLighting::LightType p_type) const;
            StringName interior_light_get_channel() const;
            StringName cab_light_get_channel(RailVehicleCabinKind::Kind p_cabin_kind) const;
            /* The channel of the model format an engine's exhaust emits on
             * (VehicleServer.emitter_channel_set_level()): engine.exhaust.<n>.output */
            StringName exhaust_get_channel(int p_exhaust) const;

        protected:
            static void _bind_methods();

        public:
            /* The vehicle stands on a track now - it was put there (vehicle_set_track()) */
            static const char *vehicle_placed_signal;
            /* The vehicle is somewhere else on the route - once a step it moved in, or once a
             * deliberate move (vehicle_move()); what draws it follows */
            static const char *vehicle_placement_changed_signal;
            /* A trainset began - of vehicles uncoupled - or ended (trainset: RID) */
            static const char *trainset_created_signal;
            static const char *trainset_freed_signal;
            /* Its vehicles are others now, a trainset just made included (trainset: RID) */
            static const char *trainset_vehicles_changed_signal;
            /* Another of its vehicles is its head now (trainset: RID) - trainset_get_head() */
            static const char *trainset_head_changed_signal;
            /* Uncoupled, p_trainset left p_new_trainset as a trainset of its own; coupled, it took
             * p_absorbed's vehicles, and p_absorbed ends (trainset, new_trainset / absorbed: RID) */
            static const char *trainset_split_signal;
            static const char *trainset_merged_signal;
            /* The vehicle left the rails (vehicle: RID, cause: RailVehicleController.DerailCause) */
            static const char *vehicle_derailed_signal;
            /* The vehicle answers to the driver of another cabin now (vehicle: RID, cabin: RID,
             * RID() when nobody drives it) - vehicle_get_driver_cabin() */
            static const char *vehicle_driver_cabin_changed_signal;
            static const char *coupler_attached_signal;
            /* A command came to the vehicle along a line of couplings (vehicle_send_line_command()),
             * sent by `sender`, in by the vehicle's `end` - just before the vehicle takes it
             * (vehicle, sender, end, command) */
            static const char *vehicle_line_command_received_signal;
            static const char *coupler_detached_signal;
            /* A coupler adapter fitted to / taken off an end of the vehicle (its controller's) */
            static const char *coupler_adapter_attached_signal;
            static const char *coupler_adapter_removed_signal;
            /* A Radio-Stop reached the vehicle and braked it (TDynamicObject::RadioStop,
             * DynObj.cpp:7229) */
            static const char *vehicle_emergency_signal_received_signal;
            /* A raised pantograph of the vehicle lost its line voltage (vehicle, pantograph: 0 or 1,
             * cause: PantographContactLoss) - on the change, as the warnings report it */
            static const char *pantograph_contact_lost_signal;

            RailVehicleServer();

            /* A VehicleServer vehicle becomes a rail vehicle: it gets a place on the route and is
             * stepped - called by whatever makes it one (RailVehicle3D, a FIZ vehicle). A vehicle
             * freed by VehicleServer is detached on its own. */
            void vehicle_attach(const RID &p_vehicle);
            void vehicle_detach(const RID &p_vehicle);
            bool vehicle_is_attached(const RID &p_vehicle) const;
            /* The rail vehicle's type - the original's CHK/MMD name, TMoverParameters::TypeName
             * (DynObj.cpp:2019) - and what it carries when the scenery places it (`loadtype`,
             * `loadcount` of a `dynamic`). Handed to its controller when it is bound. */
            void vehicle_set_type_name(const RID &p_vehicle, const String &p_type_name);
            String vehicle_get_type_name(const RID &p_vehicle) const;
            void load_set(const RID &p_vehicle, const String &p_load_name, double p_load_amount);
            /* Where the vehicle is to go: a StationServer station, and a track there when one is
             * named; no station is no destination */
            void vehicle_set_destination(const RID &p_vehicle, const RID &p_station, const RID &p_track = RID());
            RID vehicle_get_destination_station(const RID &p_vehicle) const;
            RID vehicle_get_destination_track(const RID &p_vehicle) const;
            /* So much more to get on the vehicle at the platform's side, in its own frame; an empty
             * vehicle takes p_load_name, or the first load it accepts (RailVehicleLoad::load_add()).
             * The vehicle's `load_add` command (amount, side) comes here. */
            void load_add(
                    const RID &p_vehicle, double p_amount, RailVehicleLoad::PlatformSide p_side,
                    const String &p_load_name = String());
            /* So much more to get off the vehicle at the platform's side (RailVehicleLoad::load_remove());
             * the vehicle's `load_remove` command (amount, side) comes here */
            void load_remove(const RID &p_vehicle, double p_amount, RailVehicleLoad::PlatformSide p_side);
            /* The seconds the vehicle's exchange still takes, 0 for none or a vehicle without a load */
            double load_get_exchange_time(const RID &p_vehicle) const;
            /* Wakes the vehicle's simulation, switched off while it stood with nothing to do -
             * somebody sat down to drive it */
            void vehicle_wake(const RID &p_vehicle);

            /* The rail vehicle's cabins, by what they are: the front cab (the MMD's
             * cab1definition:), the rear one (cab2definition:) and the machine room
             * (cab0definition:) - VehicleServer cabins this server knows the kind of. One of each
             * kind; RID() for a kind the vehicle lacks. Who sits in one is VehicleServer's
             * (cabin_person_enter(), cabin_person_move(), cabin_list_persons()). */
            RID vehicle_add_cabin(const RID &p_vehicle, RailVehicleCabinKind::Kind p_kind);
            RID vehicle_get_cabin(const RID &p_vehicle, RailVehicleCabinKind::Kind p_kind) const;
            /* Whether the vehicle is driven from a cab of its own - a master controller and a front
             * or rear cab: a locomotive, a control wagon, a unit's end wagon; not a unit's middle wagon,
             * which has a master controller and no cab */
            bool vehicle_has_driving_cabin(const RID &p_vehicle) const;
            RailVehicleCabinKind::Kind cabin_get_kind(const RID &p_cabin) const;
            /* The cabin whose driver the vehicle answers to - the original's occupied cab
             * (CabOccupied); RID() when nobody drives it. With more drivers than one the vehicle
             * keeps the driver it has; when that one is gone it takes the driver of the cab switched
             * on (CabActive), else the first of its cabins with a driver */
            RID vehicle_get_driver_cabin(const RID &p_vehicle) const;
            /* The cabin to take a vehicle nobody drives over in: the one facing the way it moves,
             * standing the way its reverser points, else the front one - the other end when it
             * lacks that one, then the machine room; RID() for a vehicle without cabins */
            RID vehicle_get_leading_cabin(const RID &p_vehicle);
            /* The person over to the next cabin that way: of its vehicle, else - from the end of
             * it - through the gangways to the nearest cabin of the trainset (TTrain::CabChange()
             * and OnCommand_cabchangeforward/backward, Train.cpp:8291-8352, 10324-10351). The
             * vehicle's driver switches its cab off and leaves the controls at rest; crossing to
             * another vehicle it takes that one over, whoever drove it riding along
             * (TTrain::MoveToVehicle(), Train.cpp:10879). ERR_UNAVAILABLE where there is no cabin
             * that way. */
            Error person_change_cabin(const RID &p_person, CabinChange p_direction);
            /* The rail vehicles whose position falls in p_rect (x, z) */
            TypedArray<RID> vehicle_get_rids_in_rect(const Rect2 &p_rect) const;
            /* The railway component of a kind, as VehicleServer::vehicle_component_get() answers
             * the kinds every vehicle has */
            Ref<VehicleComponent>
            vehicle_component_get(const RID &p_vehicle, RailVehicleComponentType::Type p_type) const;
            /* Coupling asked for: one more coupling of an end with the vehicle beyond it, an end
             * uncoupled where it may be, the neighbour's adapter fitted to an end and an end's
             * adapter taken off - the vehicle's own operations, done by its controller's
             * implementation (TDynamicObject::couple(), uncouple(), attach_coupler_adapter(),
             * remove_coupler_adapter()). The vehicle's commands of these names come here; the
             * adapter's two answer false when nothing was done. */
            void coupler_connect(const RID &p_vehicle, RailVehicleController::CouplerEnd p_end);
            void coupler_disconnect(const RID &p_vehicle, RailVehicleController::CouplerEnd p_end);
            bool coupler_adapter_attach(const RID &p_vehicle, RailVehicleController::CouplerEnd p_end);
            bool coupler_adapter_remove(const RID &p_vehicle, RailVehicleController::CouplerEnd p_end);
            /* Couples p_end of the vehicle to p_other_end of p_other by p_coupling, whatever the
             * gap - as a trainset is placed (TMoverParameters::Attach() with Enforce, Mover.cpp:548) */
            void coupler_attach(
                    const RID &p_vehicle, RailVehicleController::CouplerEnd p_end, const RID &p_other,
                    RailVehicleController::CouplerEnd p_other_end,
                    BitField<RailVehicleController::CouplingFlags> p_coupling);
            /* The vehicles joined to this one by every one of p_flags, in order: from the last of them
             * beyond p_end back through this one to the last on the other side (TDynamicObject::
             * GetFirstDynamic() + Next(), DynObj.cpp:501) */
            /* The coupler adapter fitted to an end: its model ("" without one), its length added to the
             * end and its height over the rail [m] */
            String coupler_get_adapter_model(const RID &p_vehicle, RailVehicleController::CouplerEnd p_end) const;
            /* Whether an end couples as an automatic coupler, its adapter's or its own */
            bool coupler_is_automatic(const RID &p_vehicle, RailVehicleController::CouplerEnd p_end) const;
            /* Where an end of the vehicle stands (world): half the vehicle's length ahead of or behind
             * its centre */
            Vector3 coupler_get_position(const RID &p_vehicle, RailVehicleController::CouplerEnd p_end) const;
            /* The end of the vehicle nearer to p_position (world), as the walk mode's commands pick it */
            RailVehicleController::CouplerEnd
            coupler_get_nearest(const RID &p_vehicle, const Vector3 &p_position) const;
            /* The couplings an end and the neighbour beyond it can join (RailVehicleController::
             * get_coupler_joinable_flags()) */
            BitField<RailVehicleController::CouplingFlags>
            coupler_get_joinable_flags(const RID &p_vehicle, RailVehicleController::CouplerEnd p_end) const;
            double coupler_get_adapter_length(const RID &p_vehicle, RailVehicleController::CouplerEnd p_end) const;
            double coupler_get_adapter_height(const RID &p_vehicle, RailVehicleController::CouplerEnd p_end) const;
            /* A line of couplings: the command goes out of the vehicle through p_end, and every vehicle
             * joined on by p_flags - as far as a coupling without them, whichever way round each
             * stands - takes it as its own (VehicleServer::vehicle_send_command()), told first where
             * it came from (vehicle_line_command_received); one without the command passes it on. A
             * plugin registers the commands it carries, as its other commands; both ways are two
             * calls. */
            void vehicle_send_line_command(
                    const RID &p_vehicle, RailVehicleController::CouplerEnd p_end,
                    BitField<RailVehicleController::CouplingFlags> p_flags, const StringName &p_command,
                    const Variant &p_p1 = Variant(), const Variant &p_p2 = Variant());
            TypedArray<RID> vehicle_get_coupled(
                    const RID &p_vehicle, RailVehicleController::CouplerEnd p_end,
                    BitField<RailVehicleController::CouplingFlags> p_flags) const;
            /* The vehicle a cab's controls drive (TDynamicObject::FindPowered(), DynObj.cpp:7772): this
             * one if it has power, else the nearest with power joined to it - within an EMU's or DMU's
             * unit, else by the control line; this one when there is none */
            RID vehicle_find_powered(const RID &p_vehicle) const;
            /* The vehicle whose pantographs the cab raises (FindPantographCarrier(), DynObj.cpp:7798):
             * one fed by a current collector, of the unit first, then of the vehicles under control;
             * an invalid RID when there is none */
            RID vehicle_find_pantograph_carrier(const RID &p_vehicle) const;


            void vehicle_set_track(
                    const RID &p_vehicle, const RID &p_track, double p_track_offset,
                    TrackServer::Direction p_track_direction);
            /* The vehicle moved p_distance [m] towards its front, at once and outside its simulation,
             * with every vehicle coupled to it, whichever way round each stands
             * (TDynamicObject::move_set(), DynObj.cpp:4302) - what the original's vehicle window
             * offers a standing train (vehicleparams.cpp:295-303) */
            void vehicle_move(const RID &p_vehicle, double p_distance);
            /* A trainset: vehicles coupled one to the next. A placed vehicle is always in one -
             * alone in its own when coupled to none. Uncoupled, a trainset becomes two; coupled, two
             * become one, the other one ending. The one that stays, keeping its RID and its name, is
             * the one with a locomotive, then the one driven, then the larger, then the front one.
             * One made here is placed by trainset_set_track(), trainset_add_vehicle() and
             * trainset_place() (TrainSet3D, a scenery's `trainset`). */
            RID trainset_create();
            void trainset_free(const RID &p_trainset);
            /* The scenery's name of the trainset, only to show it - it is held by its handle */
            void trainset_set_name(const RID &p_trainset, const String &p_name);
            String trainset_get_name(const RID &p_trainset) const;
            /* What the scenario says the train is to do - its mission - empty for none */
            void trainset_set_description(const RID &p_trainset, const String &p_description);
            String trainset_get_description(const RID &p_trainset) const;
            /* Whether the scenario offers the trainset to the player - an AI train or a decoration
             * it is not; a trainset split off keeps it */
            void trainset_set_player_drivable(const RID &p_trainset, bool p_drivable);
            bool trainset_is_player_drivable(const RID &p_trainset) const;
            /* Where the trainset's front stands - the track and the distance along it [m] */
            void trainset_set_track(const RID &p_trainset, const RID &p_track, double p_offset);
            void trainset_clear(const RID &p_trainset);
            /* The next vehicle of the trainset: which way it stands, how far behind the one before
             * it [m] (none when it stands reversed) and how it couples to the next one */
            void trainset_add_vehicle(
                    const RID &p_trainset, const RID &p_vehicle, TrackServer::Direction p_direction, double p_gap,
                    RailVehicleController::CouplingMode p_coupling_mode);
            /* Its vehicles now, end to end */
            TypedArray<RID> trainset_get_vehicles(const RID &p_trainset) const;
            TypedArray<RID> trainset_list() const;
            /* The mass of its vehicles now, their loads included [kg] */
            double trainset_get_mass(const RID &p_trainset) const;
            /* The length of its vehicles end to end [m]: their own lengths summed, as they were when
             * its vehicles last changed */
            double trainset_get_length(const RID &p_trainset) const;
            /* The trainset the vehicle is in, RID() for one never stood on a track - no trainset is
             * made of vehicles off the tracks, coupled or not */
            RID vehicle_get_trainset(const RID &p_vehicle) const;
            /* Whether the vehicle stands - as it stops and starts on its tracks (TrackServer) */
            bool vehicle_is_standing(const RID &p_vehicle) const;
            /* Whether nothing keeps the vehicle from being prepared: its engine power source's
             * own is_power_available() - a vehicle fed from the catenary needs a line voltage
             * over its line breaker's lowest - or always, for a vehicle with no such component */
            bool vehicle_is_preparable(const RID &p_vehicle) const;
            /* Stands the vehicles on the track one after another, each as long as it is, and couples
             * them (deserialize_dynamic(), simulationstateserializer.cpp:1062-1076, and endtrainset,
             * simulationstateserializer.cpp:818-837), each pair by its coupling mode of what both
             * couplers allow (RailVehicleController::coupling_mode_get_flags()) - at once, or as soon
             * as every vehicle of it has its simulation */
            void trainset_place(const RID &p_trainset);
            /* Its head - always an end vehicle - and its type, both recomputed whenever its vehicles,
             * their cabs in command or their configuration change; RID() and NONE for a trainset
             * of no vehicles */
            RID trainset_get_head(const RID &p_trainset) const;
            TrainsetType trainset_get_type(const RID &p_trainset) const;
            /* The rule the type is worked out by - the core's own (RailVehicleTrainsetClassifier)
             * until a plugin hands its own; every trainset's type is recomputed */
            void trainset_set_classifier(const Ref<RailVehicleTrainsetClassifier> &p_classifier);
            /* Whether the vehicle's front faces the end of its trainset rather than its head; a
             * vehicle alone is not reversed */
            bool vehicle_is_reversed_in_trainset(const RID &p_vehicle) const;
            /* Which way the vehicle faces in its trainset, as trainset_add_vehicle() takes it:
             * reversed when its front faces the trainset's end (vehicle_is_reversed_in_trainset()) */
            TrackServer::Direction trainset_vehicle_get_direction(const RID &p_vehicle) const;
            /* A door of the trainset not closed on p_side - the side looking towards its head - its
             * step whatever; doors closing by themselves do not count (IsAnyDoorOnlyOpen,
             * Driver.cpp:6101). A door or a step not closed (IsAnyDoorOpen, Driver.cpp:6097) is
             * either of the two. */
            bool trainset_has_door_open(const RID &p_trainset, RailVehicleController::Side p_side) const;
            /* A step of the trainset not folded on p_side (is_closed less is_door_closed,
             * Mover.cpp:8753-8754) */
            bool trainset_has_step_extended(const RID &p_trainset, RailVehicleController::Side p_side) const;
            /* A door permit given on p_side, of the trainset's vehicles needing one
             * (IsAnyDoorPermitActive, Driver.cpp:6104) */
            bool trainset_has_door_permit(const RID &p_trainset, RailVehicleController::Side p_side) const;
            /* Walks one vehicle the distance its own simulation asked for. The step does this for
             * every vehicle; on its own it is how a single vehicle is advanced deliberately. */
            void vehicle_process_movement(const RID &p_vehicle, double p_delta);

            /* What the rail does for a vehicle within a step - C++ only, called by the
             * implementation that steps its vehicles in its own phases (MaszynaMoverVehicleServer). */
            /* The vehicle moved since its position was last announced: announce it */
            void vehicle_report_position(const RID &p_vehicle);
            /* Hands the simulated vehicle its location on the route, where it has moved */
            void vehicle_update_location(const RID &p_vehicle);
            /* The nearest vehicle beyond each free end, the coupled one at a coupled end
             * (TDynamicObject::update_neighbours(), DynObj.cpp:7544) */
            void vehicle_update_neighbours(const RID &p_vehicle);
            /* The pantographs at the wire the vehicle now stands under, and the voltage they
             * feed it (DynObj.cpp:3714-3920) - before its circuits run on what they collect */
            void vehicle_collect_current(const RID &p_vehicle, double p_delta);
            /* After a step of the vehicle: if it stopped, TrackServer is told so, once, for its
             * listed track and then the other axle's when that is another. Its starting off and
             * the tracks it comes onto are reported as it moves. */
            void vehicle_report_track_standing(const RID &p_vehicle);
            /* The vehicle moved since its placement was last announced: announce it, so nothing
             * draws it a frame late */
            void vehicle_report_placement(const RID &p_vehicle);
            /* Where the vehicle's pantograph of that index (RailVehiclePantographs) stands in its own
             * space; zero for one it lacks or one without geometry */
            Vector3 pantograph_get_position(const RID &p_vehicle, int p_index) const;
            /* Where a bogie sits on the track: at the vehicle's axle on that side - the front bogie
             * at the front axle; both at the centre of a vehicle whose spacings are unknown yet */
            Transform3D bogie_get_transform(const RID &p_vehicle, RailVehicleWheels::Bogie p_bogie) const;
            /* The track the vehicle is on and where along it, measured towards its front - its
             * primary axle's (RaTrackGet(), RaTranslationGet(), DynObj.h:756-766) */
            Dictionary vehicle_get_track_position(const RID &p_vehicle) const;
            /* The tracks ahead of the vehicle the way p_direction leads - +1 towards its front, as
             * the mover's V > 0 moves it, -1 towards its rear - as far as p_distance [m], the one
             * its primary axle stands on first (TController::TableTraceRoute() starts from the active
             * axle, Driver.cpp:527-535) */
            TypedArray<TrackRouteSegment> vehicle_trace_route(const RID &p_vehicle, int p_direction, double p_distance);
            /* The nearest vehicle along the route from the vehicle's p_end (0 front, 1 rear), on the
             * tracks entered within p_distance [m] of its primary axle, null when there is none;
             * the distance is between the two primary axles, as the original's
             * (TDynamicObject::find_vehicle(), DynObj.cpp:7688) */
            Ref<RailVehicleNeighbour>
            vehicle_find_vehicle(const RID &p_vehicle, RailVehicleController::CouplerEnd p_end, double p_distance);
            /* The distance [m] between the couplers of two vehicles, measured directly from where
             * they stand (TMoverParameters::CouplerDist(), Mover.cpp:543) - what the original's
             * driver takes for a vehicle found near (scan_obstacles(), Driver.cpp:6672-6675);
             * infinite when either has no controller */
            double coupler_get_distance(const RID &p_vehicle, const RID &p_other) const;
            /* The running shape the vehicle's physics was last handed (DynObj.cpp:3145-3167): the
             * curve radius from the yaw difference of its axles, and the mean cant of both axles
             * in radians */
            Dictionary vehicle_get_curve(const RID &p_vehicle) const;
    };
} // namespace godot

VARIANT_ENUM_CAST(RailVehicleServer::CabinChange);
VARIANT_ENUM_CAST(RailVehicleServer::TrainsetType);
VARIANT_ENUM_CAST(RailVehicleServer::PantographContactLoss);
