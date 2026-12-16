#pragma once
#include "tracks/TrackServer.hpp"
#include "vehicles/base/VehicleController.hpp"
#include "vehicles/rail/RailVehicleCabinKind.hpp"
#include "vehicles/rail/RailVehicleComponentType.hpp"

namespace godot {
    /// A railway vehicle: what VehicleController says of every vehicle, plus the railway's own -
    /// its couplers and trainset, the occupied cab and the reverser, and the stepping
    /// RailVehicleServer runs it by along its track. Everything a vehicle may or may not have - the
    /// master controller, the engine, the low voltage, the radio - is a railway component
    /// (RailVehicleComponent), and fills its own state.
    class RailVehicleController : public VehicleController {
            GDCLASS(RailVehicleController, VehicleController)

        public:
            /* The original's own coupler adapter, for a vehicle whose MMD has no coupleradapter:
             * (DynObj.cpp:1765-1769) */
            static constexpr const char *DEFAULT_COUPLER_ADAPTER_MODEL = "tabor/polsprzeg";
            static constexpr double DEFAULT_COUPLER_ADAPTER_LENGTH = 0.085;
            static constexpr double DEFAULT_COUPLER_ADAPTER_HEIGHT = 0.95;

        private:
            RailVehicleCabinKind::Kind driver_cabin_kind = RailVehicleCabinKind::RAIL_VEHICLE_CABIN_NONE;
            String coupler_adapter_model = DEFAULT_COUPLER_ADAPTER_MODEL;
            double coupler_adapter_length = DEFAULT_COUPLER_ADAPTER_LENGTH;
            double coupler_adapter_height = DEFAULT_COUPLER_ADAPTER_HEIGHT;
            /* The model of the adapter fitted to each end, "" without one - the vehicle's, the
             * neighbour's model it was handed (attach_coupler_adapter(), DynObj.cpp:1754-1789) */
            String coupler_adapter_fitted_models[2];

        protected:
            static void _bind_methods();
            void _register_commands() override;
            void _unregister_commands() override;
            void _fill_state_dictionary(Dictionary &p_state) const override;

        public:
            /* Live state, read straight from the backend - nothing is stored. Public because it
             * is: every one of these is bound for GDScript, and a reader in C++ - the node that
             * draws the vehicle, a component of another kind - has the same right to it as a
             * script has. */
            virtual Direction get_direction_absolute() const = 0;
            virtual int get_train_damage() const = 0;
            /* The rotating masses' share of the vehicle's mass [kg] (Mred) - as the simulation
             * holds it, which the wheels may have derived from their own inertia */
            virtual double get_mass_reduced() const = 0;
            /* A coupler pulled past its strength (stretch_duration > 0, Mover.cpp:5405) */
            virtual bool get_coupler_stretched() const = 0;
            /* The passengers' compartment lights switched on, and lit (CompartmentLights.is_enabled,
             * is_active) */
            virtual bool get_compartment_lights_enabled() const = 0;
            virtual bool get_compartment_lights_active() const = 0;

            /* Why a vehicle left the rails (DerailReason, Mover.cpp:1242-1372) */
            enum DerailCause {
                DERAIL_CAUSE_NONE = 0,
                DERAIL_CAUSE_NO_RAIL = 1,
                DERAIL_CAUSE_CURVE = 2,
                DERAIL_CAUSE_WIDE_GAUGE = 3,
                DERAIL_CAUSE_TRACK_CATEGORY = 4,
                DERAIL_CAUSE_COLLISION = 5,
            };
            /* Why the vehicle left the rails; none while it is on them (DerailReason) */
            virtual DerailCause get_derail_cause() const = 0;

            /* What the track under the vehicle is to it, handed down by RailVehicleServer as the vehicle
             * moves (the original's TTrackShape and TTrackParam, TDynamicObject::Update(),
             * DynObj.cpp:3145-3240) */
            struct TrackConditions {
                    /* [m], signed as the original's ts.R; 0 on a straight */
                    double radius = 0.0;
                    /* the mean cant of both bogies [rad] (ts.dHrail) */
                    double cant = 0.0;
                    /* the rise towards the vehicle's front, as a sine (ts.dHtrack) */
                    double grade = 0.0;
                    /* [m] */
                    double gauge = TrackServer::DEFAULT_TRACK_WIDTH;
                    double friction = TrackServer::DEFAULT_TRACK_FRICTION;
                    TrackServer::TrackTypeGroup group = TrackServer::GROUP_RAIL;
                    BitField<TrackServer::TrackDamage> damage = TrackServer::TRACK_DAMAGE_NONE;
            };

            /* shared enum for every FIZ "...Start=" device activation mode field (Cntrl. section) */
            enum StartMode {
                START_MODE_DISABLED,
                START_MODE_MANUAL,
                START_MODE_AUTOMATIC,
                START_MODE_MANUAL_WITH_AUTO_FALLBACK,
                START_MODE_CONVERTER,
                START_MODE_BATTERY,
                START_MODE_DIRECTION,
            };

            /* The ends of a vehicle, as the original numbers them (end::front, end::rear, MOVER.h) */
            enum CouplerEnd {
                COUPLER_END_FRONT = 0,
                COUPLER_END_REAR = 1,
            };

            /* What joins two coupled vehicles; the flags combine into a coupling. Permanent marks the
             * couplings inside one unit. The interface's own bits: a backend maps them onto its own
             * (the names follow the original's enum coupling, MOVER.h:162). */
            enum CouplingFlags {
                COUPLING_FLAG_NONE = 0x0,
                COUPLING_FLAG_COUPLER = 0x1,
                COUPLING_FLAG_BRAKEHOSE = 0x2,
                COUPLING_FLAG_CONTROL = 0x4,
                COUPLING_FLAG_HIGHVOLTAGE = 0x8,
                COUPLING_FLAG_GANGWAY = 0x10,
                COUPLING_FLAG_MAINHOSE = 0x20,
                COUPLING_FLAG_HEATING = 0x40,
                COUPLING_FLAG_PERMANENT = 0x80,
                COUPLING_FLAG_POWER_24V = 0x100,
                COUPLING_FLAG_POWER_110V = 0x200,
                COUPLING_FLAG_POWER_3X400V = 0x400,
            };

            /* How a trainset's vehicle couples to the next one; which flags that takes depends on
             * what the couplers of both allow (coupling_mode_get_flags()) */
            enum CouplingMode {
                /* Not coupled */
                COUPLING_MODE_NONE,
                /* The coupler alone */
                COUPLING_MODE_COUPLER,
                /* The coupler and the brake hose */
                COUPLING_MODE_BRAKE,
                /* Everything both couplers allow */
                COUPLING_MODE_FULL,
                /* Everything both couplers allow, for good - inside one unit */
                COUPLING_MODE_PERMANENT,
            };

            /* The sides of a vehicle, looking from its front */
            enum Side {
                SIDE_RIGHT,
                SIDE_LEFT,
            };

            /* The other end of the same vehicle - what a walk along a trainset leaves a vehicle by */
            static CouplerEnd opposite_end(CouplerEnd p_end);
            /* The flags p_mode couples two ends by, of p_joinable - what both of their couplers allow
             * (get_coupler_joinable_flags()) */
            static BitField<CouplingFlags>
            coupling_mode_get_flags(CouplingMode p_mode, BitField<CouplingFlags> p_joinable);
            /* The inspector's hint of a CouplingFlags property (PROPERTY_HINT_FLAGS) */
            static String coupling_flags_hint();
            /* The inspector's hint of a CouplingMode property (PROPERTY_HINT_ENUM) */
            static String coupling_mode_hint();

            enum TrainPowerSource {
                POWER_SOURCE_NOT_DEFINED,
                POWER_SOURCE_INTERNAL,
                POWER_SOURCE_TRANSDUCER,
                POWER_SOURCE_GENERATOR,
                POWER_SOURCE_ACCUMULATOR,
                POWER_SOURCE_CURRENTCOLLECTOR,
                POWER_SOURCE_POWERCABLE,
                POWER_SOURCE_HEATER,
                POWER_SOURCE_MAIN
            };

            enum TrainPowerType {
                POWER_TYPE_NONE,
                POWER_TYPE_BIO,
                POWER_TYPE_MECH,
                POWER_TYPE_ELECTRIC,
                POWER_TYPE_STEAM
            };

            /// The trainset this vehicle belongs to gained or lost a vehicle
            static const char *trainset_changed_signal;
            /// One coupling flag attached / detached, once per event. Two signals rather than
            /// one carrying a direction: every listener would have opened by branching on it.
            static const char *coupler_attached_signal;
            static const char *coupler_detached_signal;
            /// A coupler adapter was fitted to / taken off an end (TDynamicObject::attach_coupler_adapter(),
            /// remove_coupler_adapter(), DynObj.cpp:1754-1810)
            static const char *coupler_adapter_attached_signal;
            static const char *coupler_adapter_removed_signal;
            /// The vehicle left the rails, once (dtrain_out set, EventFlag; DynObj.cpp:5207-5214)
            static const char *derailed_signal;
            /// The cab switched on or the one in command is another now (CabActive, IsCabMaster())
            static const char *active_cabin_changed_signal;

            virtual void cab_activation(bool p_enabled) = 0;
            /* The track under the vehicle, as RailVehicleServer finds it where the vehicle stands -
             * state its owner hands down, no command */
            void set_track_conditions(const TrackConditions &p_conditions);
            /* The body off its track [m]: x to the left, y up - a derailed vehicle's (OffsetTrackH,
             * OffsetTrackV, Mover.cpp:1289-1293) */
            virtual Vector2 get_body_offset() const = 0;
            /* The rails' friction the wheels have now: the track's, times the scenery's and the
             * weather's (tp.friction, DynObj.cpp:3176) */
            double get_track_friction() const;
            /* The compartment lights switched on, or their "off" switch (CompartmentLightsSwitch(),
             * CompartmentLightsSwitchOff()) */
            virtual void compartment_lights(bool p_enabled) = 0;
            virtual void compartment_lights_switch_off(bool p_enabled) = 0;
            virtual void cab_activation_auto() = 0;
            /* The cab switched off as the vehicle switches it off by itself, when the FIZ lets it
             * (CabDeactivisationAuto(), Train.cpp:10336) */
            virtual void cab_deactivation_auto() = 0;
            /* The controls a cab change leaves at rest - the brake handle at its neutral, the
             * controllers at zero (TMoverParameters::ChangeCab(), Mover.cpp:735-749) */
            virtual void cab_controls_reset() = 0;
            /* The kind of cabin its driver sits in, handed down by RailVehicleServer whenever it
             * changes - C++ only and unbound: who sits where is VehicleServer's to tell */
            virtual void set_driver_cabin_kind(RailVehicleCabinKind::Kind p_kind);
            RailVehicleCabinKind::Kind get_driver_cabin_kind() const;
            /* The kind of cabin whose cab is switched on (CabActive), NONE with none - C++ only:
             * RailVehicleServer reads it to choose between the drivers of one vehicle */
            virtual RailVehicleCabinKind::Kind get_active_cabin_kind() const = 0;
            /* Its driver went over to another vehicle: the cab switched off, the brake handle at its
             * neutral, the controllers at zero (TTrain::MoveToVehicle(), Train.cpp:10950-10954) -
             * command cabin_leave, sent by RailVehicleServer::person_change_cabin() */
            virtual void cabin_leave() = 0;
            /* A driver came over from another vehicle: the pipe pressure limit taken from the pipe,
             * the cab switched on (Train.cpp:10976-10977) - command cabin_enter, as cabin_leave() */
            virtual void cabin_enter() = 0;
            /* The main circuit's ground relay reset (maincircuitgroundreset, RelayReset(), Mover.cpp:6653) */
            virtual void ground_relay_reset() = 0;
            /* The anti-slip brake pressed (antislip, AntiSlippingButton()) */
            virtual void antislip() = 0;
            virtual void main_controller_increase(int p_step = 1) = 0;
            virtual void main_controller_decrease(int p_step = 1) = 0;
            /* The master controller put at a position at once, as the original's driver sets
             * MainCtrlPos of an EIM controller (Driver.cpp:3771-3816, 4284-4290): no step, so the
             * relay time a step restarts goes on (CheckEIMIC(), Mover.cpp) */
            virtual void main_controller_set_position(int p_position) = 0;
            virtual void second_controller_increase(int p_step = 1) = 0;
            virtual void second_controller_decrease(int p_step = 1) = 0;
            virtual void direction_increase() = 0;
            virtual void direction_decrease() = 0;
            virtual double process_movement(double p_delta) = 0;
            virtual void update_location() = 0;
            /* The vehicle nearest beyond p_end, p_track_distance [m] along the track between the
             * two vehicles' primary axles, facing it with p_other_end */
            virtual void update_neighbour(
                    CouplerEnd p_end, const Ref<RailVehicleController> &p_other, CouplerEnd p_other_end,
                    double p_track_distance) = 0;
            /* Nothing beyond p_end within the scan range */
            virtual void clear_neighbour(CouplerEnd p_end) = 0;
            /* The distance [m] between this vehicle's couplers and p_other's, measured directly from
             * where the two stand (TMoverParameters::CouplerDist(), Mover.cpp:543) */
            virtual double get_coupler_distance(const Ref<RailVehicleController> &p_other) const = 0;
            virtual void compute_forces(double p_delta) = 0;
            virtual void compute_movement(double p_delta) = 0;
            virtual void compute_fast_movement(double p_delta) = 0;
            virtual void
            couple(const Ref<RailVehicleController> &p_other, CouplerEnd p_end, CouplerEnd p_other_end,
                   BitField<CouplingFlags> p_coupling) = 0;
            virtual void uncouple(CouplerEnd p_end) = 0;
            virtual bool is_coupled(CouplerEnd p_end) const = 0;
            /* Whether this end is joined by every one of p_flags (TestFlag(Couplers[end].CouplingFlag, ...)) */
            virtual bool is_coupled_by(CouplerEnd p_end, BitField<CouplingFlags> p_flags) const = 0;
            /* Which of the two vehicles coupled at an end draws the coupler itself */
            virtual bool is_coupling_owner(CouplerEnd p_end) const = 0;
            /* Coupling as the implementation does it, asked for by RailVehicleServer only (its
             * coupler_connect(), coupler_disconnect(), coupler_adapter_attach(),
             * coupler_adapter_remove() and the vehicle's commands of those names) - C++ only. One
             * more coupling of an end with the vehicle beyond it, and an end uncoupled where it
             * may be (TDynamicObject::couple(), uncouple()) */
            virtual void coupler_connect(CouplerEnd p_end) = 0;
            virtual void coupler_disconnect(CouplerEnd p_end) = 0;
            /* The adapter of the neighbour beyond an end (its coupleradapter:, or the original's own
             * when it has none) fitted to that end, with room left for it, and an end's adapter taken
             * off (attach_coupler_adapter(), remove_coupler_adapter()); false when nothing was done */
            virtual bool coupler_adapter_attach(CouplerEnd p_end) = 0;
            virtual bool coupler_adapter_remove(CouplerEnd p_end) = 0;
            /* The adapter of the vehicle coupled at an end fitted to it, whatever the room - a
             * trainset the scenery couples (AttachNext()) */
            virtual bool coupler_adapter_fit(CouplerEnd p_end) = 0;
            /* Whether an end couples as an automatic coupler, its adapter's or its own
             * (TCoupling::type(), MOVER.h:800) */
            virtual bool is_coupler_automatic(CouplerEnd p_end) const = 0;
            /* The couplings this end and the neighbour beyond it can join: what both couplers allow, the
             * control line only between equal control types; none without a neighbour */
            virtual BitField<CouplingFlags> get_coupler_joinable_flags(CouplerEnd p_end) const = 0;
            /* The model of the adapter fitted to an end, "" without one */
            String get_coupler_adapter_fitted_model(CouplerEnd p_end) const;
            /* The fitted adapter's length added to the end and its height over the rail [m] */
            virtual double get_coupler_adapter_fitted_length(CouplerEnd p_end) const = 0;
            virtual double get_coupler_adapter_fitted_height(CouplerEnd p_end) const = 0;
            /* The end signal plates hung at an end: whether they are up, and put up or taken down
             * (the end_signals command) */
            virtual bool get_end_signals_enabled(CouplerEnd p_end) const = 0;
            virtual void end_signals(CouplerEnd p_end, bool p_enabled) = 0;
            /* The plates of an end put up when they are down, otherwise taken down (the
             * end_signals_toggle command) */
            void end_signals_toggle(CouplerEnd p_end);

        protected:
            /* The track under the vehicle, as RailVehicleServer last handed it down */
            TrackConditions track_conditions;
            /* By the backend, when it fits an adapter to an end or takes it off ("") */
            void _set_coupler_adapter_fitted_model(CouplerEnd p_end, const String &p_model);

        public:
            /* coupleradapter: of the MMD - the adapter this vehicle hands a neighbour of another
             * coupler type: its model, its length and its height over the rail [m]; the original's
             * own without the key (DynObj.cpp:1765-1773, 5284-5292) */
            void set_coupler_adapter_model(const String &p_value);
            String get_coupler_adapter_model() const;
            void set_coupler_adapter_length(double p_value);
            double get_coupler_adapter_length() const;
            void set_coupler_adapter_height(double p_value);
            double get_coupler_adapter_height() const;
            virtual Ref<RailVehicleController> get_coupled_controller(CouplerEnd p_end) const = 0;
            /* Wakes the simulation the vehicle switched off while it stood with nothing to do -
             * somebody took it (RailVehicleServer::vehicle_wake()) */
            virtual void wake() = 0;
            /* The end of the coupled vehicle facing this one (TCoupling::ConnectedNr); only while
             * is_coupled(p_end) */
            virtual CouplerEnd get_coupled_end(CouplerEnd p_end) const = 0;
            /* The railway component of a kind, or null when this vehicle has none; every one of a
             * kind - a vehicle has two couplers, one per end */
            Ref<VehicleComponent> get_rail_component(RailVehicleComponentType::Type p_type) const;
            TypedArray<VehicleComponent> find_rail_components(RailVehicleComponentType::Type p_type) const;

        private:
            /* The name of the vehicle's type - the original's CHK/MMD name TMoverParameters keeps
             * as TypeName (DynObj.cpp:2019) */
            String type_name = "";
            /* What the vehicle carries when the scenery places it, as the `.scn` names it - the
             * amount and the cargo's own name (`loadcount` and `loadtype` of a `dynamic`). The
             * simulation takes both at once, and it reads more than cargo out of them: `pantstate`
             * is how a scenery starts a locomotive with its pantographs already up. */
            String load_name = "";
            double load_amount = 0.0;
            /* The coupling that holds the vehicles of one unit together - permanent inside a
             * multiple unit, the control lines elsewhere: what the unit's powered car is found
             * along */
            BitField<CouplingFlags> unit_coupling = COUPLING_FLAG_CONTROL;
            double reduced_mass = 0.0;
            double sand_capacity = 0.0;
            double heating_power = 0.0;
            double light_power = 0.0;
            /* Whether each end has end signal plates to hang - both, unless whoever builds the
             * vehicle knows better */
            bool front_end_signals_fitted = true;
            bool rear_end_signals_fitted = true;


        public:
            MAKE_GS(String, type_name);
            MAKE_GS(String, load_name);
            MAKE_GS(double, load_amount);
            MAKE_GS_NR(BitField<CouplingFlags>, unit_coupling);
            MAKE_GS(double, reduced_mass);
            MAKE_GS(double, sand_capacity);
            MAKE_GS(double, heating_power);
            MAKE_GS(double, light_power);
            MAKE_GS(bool, front_end_signals_fitted);
            MAKE_GS(bool, rear_end_signals_fitted);
    };
} // namespace godot

VARIANT_ENUM_CAST(RailVehicleController::TrainPowerSource);
VARIANT_ENUM_CAST(RailVehicleController::TrainPowerType);
VARIANT_ENUM_CAST(RailVehicleController::CouplerEnd);
VARIANT_ENUM_CAST(RailVehicleController::Side);
VARIANT_BITFIELD_CAST(RailVehicleController::CouplingFlags);
VARIANT_ENUM_CAST(RailVehicleController::CouplingMode);
VARIANT_ENUM_CAST(RailVehicleController::DerailCause);
VARIANT_ENUM_CAST(RailVehicleController::StartMode);
