#pragma once
#include "VehicleComponent.hpp"
#include "VehicleInteractivePart.hpp"
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/variant/typed_array.hpp>

namespace godot {
    /* The parts of a vehicle the player operates outside the cab - flaps, hatches, lids - and the
     * position each stands at. Of no simulation backend: its configuration is its parts
     * (VehicleInteractivePart), its state where each stands; it moves each from position to position
     * over its operating time and sets it to the vehicle's channel (VehicleServer.part_set_position()),
     * which its models are posed by, turned as the part's configuration says. A part's property set
     * is the component's configuration changed (apply_config()), the positions kept. Operated by the
     * vehicle's commands `part_toggle` and `part_set`. */
    class VehicleInteractiveParts : public VehicleComponent {
            GDCLASS(VehicleInteractiveParts, VehicleComponent)

        public:
            static void _bind_methods();
            /* The vehicle's commands the parts are operated by */
            static const char *toggle_command;
            static const char *set_command;

        private:
            TypedArray<VehicleInteractivePart> parts;
            /* Of each part by its name: where it stands, where it goes, and how fast [1/s] */
            struct Motion {
                    double position = 0.0;
                    double target = 0.0;
                    double step = 0.0;
                    int states = VehicleInteractivePart::DEFAULT_STATES;
            };
            HashMap<StringName, Motion> motions;
            /* The parts on their way, the only ones a tick looks at */
            Vector<StringName> moving;

            void _move(const StringName &p_part, double p_target);
            void _on_part_changed();

        protected:
            void _apply_configuration() override;
            void _do_process_component(double p_delta) override;
            void _register_commands() override;
            void _unregister_commands() override;

        public:
            int get_component_type() const override;

            void set_parts(const TypedArray<VehicleInteractivePart> &p_parts);
            TypedArray<VehicleInteractivePart> get_parts() const;

            /* The part moved to its next position, after its last back to the first */
            void part_toggle(const StringName &p_part);
            /* The part moved to p_position, 0 to 1 */
            void part_set(const StringName &p_part, double p_position);
            /* Where the part stands now, 0 to 1 */
            double part_get_position(const StringName &p_part) const;

            void _fill_state_dictionary(Dictionary &p_state) const override;
            void _fill_config_dictionary(Dictionary &p_config) const override;
    };
} // namespace godot
