#pragma once
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector3.hpp>

namespace godot {
    /* An order for a driver (DriverServer::driver_send_command()): a scenario's command with its two
     * values and, for one sent from a place - an event or a memory cell standing somewhere - that
     * place. Whether it has one comes from how it was made, never from a flag beside the place: an
     * order from a place at the world's origin still has its place. It does not change once made. */
    class DriverCommand : public RefCounted {
            GDCLASS(DriverCommand, RefCounted)

        private:
            String command;
            double value1 = 0.0;
            double value2 = 0.0;
            /// Set only by create_from()
            bool from_origin = false;
            Vector3 origin;

        protected:
            static void _bind_methods();

        public:
            /// An order given from no place
            static Ref<DriverCommand> create(const String &p_command, double p_value1, double p_value2);
            /// An order sent from p_origin, where what sent it stands
            static Ref<DriverCommand>
            create_from(const String &p_command, double p_value1, double p_value2, const Vector3 &p_origin);

            String get_command() const;
            double get_value1() const;
            double get_value2() const;
            bool has_origin() const;
            /// Where the order was sent from; Vector3() for one with no place (has_origin())
            Vector3 get_origin() const;
    };
} // namespace godot
