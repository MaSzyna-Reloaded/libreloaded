#pragma once
#include "RailVehicleEngine.hpp"
#include "macros.hpp"
#include "vehicles/rail/RailVehicleController.hpp"
#include "vehicles/rail/RailVehicleTractionMotorsUnit.hpp"

namespace godot {
    class VehicleController;
    class RailVehicleCircuitUnit;

    class RailVehicleElectricEngine : public RailVehicleEngine {
            GDCLASS(RailVehicleElectricEngine, RailVehicleEngine)


        protected:
            /* The units the engine is composed of, installed by the implementation that owns them */
            const RailVehicleCircuitUnit *circuit_unit = nullptr;
            const RailVehicleTractionMotorsUnit *traction_motors_unit = nullptr;

        public:
            void _fill_state_dictionary(Dictionary &p_state) const override;

            /* Fed from the catenary - a diesel has none of these */
            bool get_camshaft_available() const;
            bool get_converter_overload() const;
            double get_line_breaker_delay() const;
            double get_line_breaker_initial_delay() const;
            bool get_line_breaker_closes_at_no_power() const;

            /* The traction motors (RailVehicleTractionMotorsUnit) */
            double get_motor_current() const;
            /* The voltage on the motors [V] (EngineVoltage) */
            double get_engine_voltage() const;
            /* The current drawn from the high voltage line [A] (Itot) */
            double get_total_current() const;
            double get_circuit_imax() const;
            bool get_dynamic_brake_active() const;
            bool get_fuse_active() const;
            bool get_motor_connectors_open() const;
            bool is_line_contactor_closed() const;
            bool is_pressure_switch_tripped() const;
            /* "zbij nadmiarowy" and the line contactors */
            void fuse_reset();
            void set_motor_connectors_open(bool p_open);

            bool get_contactors_active() const;
            bool get_diff_relay_active() const;
            bool get_resistors_active() const;
            bool get_vent_overload_active() const;
            bool get_highcurrent_active() const;
            bool get_mainbreaker_active() const;

            static void _bind_methods();

        private:
            int circuit_imax_low = 0;
            int circuit_imax_high = 0;
            int circuit_imin_low = 0;
            int circuit_imin_high = 0;

            /* Cntrl. (elektryczne) */
            RailVehicleController::StartMode cntrl_converter_overload_relay_start_mode =
                    RailVehicleController::START_MODE_MANUAL;
            RailVehicleController::StartMode cntrl_main_switch_start_mode = RailVehicleController::START_MODE_MANUAL;

        public:
            MAKE_GS(int, circuit_imax_low);
            MAKE_GS(int, circuit_imax_high);
            MAKE_GS(int, circuit_imin_low);
            MAKE_GS(int, circuit_imin_high);

            MAKE_GS_NR(RailVehicleController::StartMode, cntrl_converter_overload_relay_start_mode);
            MAKE_GS_NR(RailVehicleController::StartMode, cntrl_main_switch_start_mode);

            void converter_fuse_reset();
            /* The converter's overload relay trips (RailVehicleCircuitUnit::converter_overload_trip()),
             * whoever finds the converter overloaded - the relay is reset by converter_fuse_reset() */
            void converter_overload_trip();

        protected:
            void _register_commands() override;
            void _unregister_commands() override;
            void _apply_configuration() override;
    };
} // namespace godot
