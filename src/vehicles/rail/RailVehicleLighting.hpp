#pragma once
#include "macros.hpp"
#include "vehicles/rail/RailVehicleComponent.hpp"
#include "vehicles/rail/RailVehicleController.hpp"
#include "vehicles/rail/RailVehicleDimmerListItem.hpp"
#include "vehicles/rail/RailVehicleElectricEngine.hpp"
#include "vehicles/rail/RailVehicleLightListItem.hpp"
#include <godot_cpp/classes/node.hpp>
#include <unordered_map>

namespace godot {
    class VehicleController;
    class RailVehicleLighting : public RailVehicleComponent {
            GDCLASS(RailVehicleLighting, RailVehicleComponent);


        public:
            int get_component_type() const override {
                return VehicleComponentType::COMPONENT_LIGHTING;
            }

        private:
            static void _bind_methods();
            /* The position of the headlights' dimmer in dimmer_list_positions - the vehicle's, not the
             * simulation's */
            int dimmer_position = 0;

        public:
            /* Live state, read straight from the backend - nothing is stored. */
            virtual int get_position() const = 0;
            virtual double get_power() const = 0;
            virtual int get_power_source() const = 0;
            virtual bool get_front_headlight_upper_enabled() const = 0;
            virtual bool get_front_headlight_left_enabled() const = 0;
            virtual bool get_front_headlight_right_enabled() const = 0;
            virtual bool get_front_redmarker_left_enabled() const = 0;
            virtual bool get_front_redmarker_right_enabled() const = 0;
            virtual bool get_rear_headlight_upper_enabled() const = 0;
            virtual bool get_rear_headlight_left_enabled() const = 0;
            virtual bool get_rear_headlight_right_enabled() const = 0;
            virtual bool get_rear_redmarker_left_enabled() const = 0;
            virtual bool get_rear_redmarker_right_enabled() const = 0;
            virtual bool get_active_headlight_upper_enabled() const = 0;
            virtual bool get_active_headlight_left_enabled() const = 0;
            virtual bool get_active_headlight_right_enabled() const = 0;
            virtual bool get_active_redmarker_left_enabled() const = 0;
            virtual bool get_active_redmarker_right_enabled() const = 0;
            virtual bool get_opposite_headlight_upper_enabled() const = 0;
            virtual bool get_opposite_headlight_left_enabled() const = 0;
            virtual bool get_opposite_headlight_right_enabled() const = 0;
            virtual bool get_opposite_redmarker_left_enabled() const = 0;
            virtual bool get_opposite_redmarker_right_enabled() const = 0;
            enum LightEnd { LIGHT_END_FRONT, LIGHT_END_REAR };
            enum LightType {
                LIGHT_TYPE_HEADLIGHT_UPPER,
                LIGHT_TYPE_HEADLIGHT_LEFT,
                LIGHT_TYPE_HEADLIGHT_RIGHT,
                LIGHT_TYPE_REDMARKER_LEFT,
                LIGHT_TYPE_REDMARKER_RIGHT,
                LIGHT_TYPE_HIGH_BEAM_LEFT,
                LIGHT_TYPE_HIGH_BEAM_RIGHT,
            };

        protected:
            void _register_commands() override;
            void _unregister_commands() override;

        public:
            static const char *selector_position_changed_signal;

        private:
            bool lights_wrap_selector = false;
            /* MOVER.h:1701 LightsDefPos */
            int lights_default_selector_position = 1;
            /* Headlights: defaults of MOVER.h:2273-2280 */
            Color head_light_color = Color(1, 1, 1);
            double head_light_dimmed_multiplier = 0.6;
            double head_light_normal_multiplier = 1.0;
            double head_light_high_beam_dimmed_multiplier = 2.5;
            double head_light_high_beam_normal_multiplier = 2.8;
            int instrument_type = 0;
            /* Whether each end has red markers - both, unless whoever builds the vehicle knows
             * better */
            bool front_redmarkers_fitted = true;
            bool rear_redmarkers_fitted = true;
            /* The headlights' dimmer: what each of its positions does, whether it wraps around and the
             * position it starts at. Without a list it has the positions of a plain dim switch: normal
             * and dimmed */
            bool dimmer_list_cycle = false;
            int dimmer_list_default_position = 0;
            TypedArray<RailVehicleDimmerListItem> dimmer_list_positions;
            /* What the dimmer's current position does; empty without a list or past its end */
            Ref<RailVehicleDimmerListItem> _get_dimmer_item() const;

        public:
            /* The positions a dimmer without a list has: normal (0) and dimmed (1) */
            static constexpr int DEFAULT_DIMMER_POSITION_COUNT = 2;
            static constexpr int DEFAULT_DIMMER_DIMMED_POSITION = 1;
            MAKE_GS(bool, lights_wrap_selector);
            MAKE_GS(int, lights_default_selector_position);
            MAKE_GS(Color, head_light_color);
            MAKE_GS(double, head_light_dimmed_multiplier);
            MAKE_GS(double, head_light_normal_multiplier);
            MAKE_GS(double, head_light_high_beam_dimmed_multiplier);
            MAKE_GS(double, head_light_high_beam_normal_multiplier);
            MAKE_GS(int, instrument_type);
            MAKE_GS(bool, front_redmarkers_fitted);
            MAKE_GS(bool, rear_redmarkers_fitted);
            MAKE_GS(bool, dimmer_list_cycle);
            MAKE_GS_NR(TypedArray<RailVehicleDimmerListItem>, dimmer_list_positions);
            int get_dimmer_list_default_position() const;
            /* Also puts the dimmer at that position: it is where the vehicle starts */
            void set_dimmer_list_default_position(int p_position);
            virtual TypedArray<RailVehicleLightListItem> get_lights_list() = 0;
            virtual void set_lights_list(const TypedArray<RailVehicleLightListItem> &p_list) = 0;
            virtual void increase_light_selector_position() = 0;
            virtual void decrease_light_selector_position() = 0;
            /* The headlights' dimmer: a plain dim switch puts it at its dimmed position or its normal
             * one, a dimmer of more positions is moved one at a time (wrapping around only with
             * dimmer_list_cycle) */
            void headlights_dim(bool p_enabled);
            void headlights_dimmer_increase();
            void headlights_dimmer_decrease();
            int get_dimmer_position() const;
            int get_dimmer_position_count() const;
            /* What the dimmer's position does to the headlights: dims them, lights their high beam or
             * puts them out */
            bool get_headlights_dimmed() const;
            bool get_headlights_high_beam() const;
            bool get_headlights_off() const;
            /* Whether any lamp is lit at either end (iLights[front] != 0 || iLights[rear] != 0) - what
             * an instrument light of the head lights follows (Train.cpp:9570) */
            virtual bool get_any_light_enabled() const = 0;
            // Direct per-light override, independent of the light selector above - lights or puts
            // out one lamp of one end, whatever the selector would set. p_light matches the short
            // name half of this class's own state keys (state key = "lights_" + p_light +
            // "_enabled"): e.g. "front_headlight_left", "rear_redmarker_right".
            virtual void light(const String &p_light, bool p_enabled) = 0;
            // Whether the lamp light() names is lit, by the same name
            virtual bool light_is_enabled(const String &p_light) const = 0;
            // Cab-relative toggle for the actual MMD cabin switches (upperlight_sw:/leftlight_sw:
            // /rightlight_sw:/leftend_sw:/rightend_sw:/rearupperlight_sw:/rearleftlight_sw:/
            // rearrightlight_sw:/rearleftend_sw:/rearrightend_sw:) - resolves which physical end
            // to toggle from the currently active cab, unlike light() above (a fixed-end direct
            // override for debugging). p_light is the MMD label's own suffix, e.g. "upper",
            // "left", "leftend", "rearupper", "rearleftend".
            virtual void light_switch(const String &p_light, bool p_enabled) = 0;
            // The red markers of one end: both put out when both are lit, otherwise both lit
            virtual void redmarkers_toggle(RailVehicleController::CouplerEnd p_end) = 0;
    };
} // namespace godot

VARIANT_ENUM_CAST(RailVehicleLighting::LightEnd);
VARIANT_ENUM_CAST(RailVehicleLighting::LightType);
