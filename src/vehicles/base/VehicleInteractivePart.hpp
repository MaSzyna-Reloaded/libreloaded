#pragma once
#include <godot_cpp/classes/resource.hpp>

namespace godot {
    /* One part of a vehicle the player operates outside the cab - a hood's flap, a hatch, a box's
     * lid - as the vehicle is described: the part's name as its model names it
     * (vehicle.part.<name>), what is shown over it, how many positions it stands at, how long it
     * takes to go from one end to the other, and how its node turns - about its axis, by its angle
     * open at the last position, within its limits. Its position is the vehicle's state
     * (VehicleInteractiveParts); a property set is announced by `changed`. */
    class VehicleInteractivePart : public Resource {
            GDCLASS(VehicleInteractivePart, Resource)

        public:
            static void _bind_methods();

            /* A flap's: closed and open */
            static constexpr int DEFAULT_STATES = 2;
            /* How long a part takes from one end to the other unless described [s] */
            static constexpr double DEFAULT_OPERATING_TIME = 1.0;
            /* How far a part turns open unless described [deg] */
            static constexpr double DEFAULT_OPENING_ANGLE = 90.0;

        private:
            StringName part_name;
            String caption;
            int states = DEFAULT_STATES;
            double operating_time = DEFAULT_OPERATING_TIME;
            Vector3 axis = Vector3(1.0, 0.0, 0.0);
            double opening_angle = DEFAULT_OPENING_ANGLE;
            Vector2 limits;

        public:
            void set_part_name(const StringName &p_value);
            StringName get_part_name() const;
            void set_caption(const String &p_value);
            String get_caption() const;
            void set_states(int p_value);
            int get_states() const;
            void set_operating_time(double p_value);
            double get_operating_time() const;
            /* In the part's node's own frame */
            void set_axis(const Vector3 &p_value);
            Vector3 get_axis() const;
            /* [deg] at the last position, 0 the model's pose */
            void set_opening_angle(double p_value);
            double get_opening_angle() const;
            /* The least and the greatest turn [deg]; none of both 0 */
            void set_limits(const Vector2 &p_value);
            Vector2 get_limits() const;
    };
} // namespace godot
