#pragma once
#include "macros.hpp"
#include "vehicles/rail/RailVehicleComponent.hpp"
#include <godot_cpp/templates/hash_map.hpp>

namespace godot {
    class VehicleController;
    class RailVehicleDoors : public RailVehicleComponent {
            GDCLASS(RailVehicleDoors, RailVehicleComponent)


        public:
            /// A side's doors came fully open (side: RailVehicleController.Side)
            static const char *doors_opened_signal;
            /// A side's doors came fully closed (side: RailVehicleController.Side)
            static const char *doors_closed_signal;
            /// The id of a side's p_number-th door part, counted from the vehicle's front
            /// (door.left.0: the model format's vehicle.door.left.0), and the channel its animation
            /// follows (part.door.left.0.position)
            static StringName door_part_id(RailVehicleController::Side p_side, int64_t p_number);
            static StringName door_part_channel(RailVehicleController::Side p_side, int64_t p_number);

            int get_component_type() const override {
                return VehicleComponentType::COMPONENT_DOORS;
            }

        private:
            static void _bind_methods();

            /* The generic operations (the model format's interaction operation) done to a door part
             * (door.<left|right>.<n>): toggled, opened or closed by its side's doors as a passenger's
             * handle works them - of doors the simulation works; a door worked by hand alone is left
             * to its channel (VehicleServer) - and a request to open or to close its side's doors,
             * taken by the vehicle first, then sent along the trainset. Each answers whether it did it */
            enum DoorOperation {
                DOOR_OPERATION_TOGGLE,
                DOOR_OPERATION_OPEN,
                DOOR_OPERATION_CLOSE,
                DOOR_OPERATION_REQUEST_OPEN,
                DOOR_OPERATION_REQUEST_CLOSE,
                DOOR_OPERATION_COUNT
            };
            static const char *const DOOR_OPERATIONS[DOOR_OPERATION_COUNT];
            Callable _door_operation_callable(DoorOperation p_operation);
            bool _door_operation(const StringName &p_target, const StringName &p_part, int64_t p_operation);
            /* A request of the trainset's side (the side looking towards its head) taken as this
             * vehicle's side's - the command along the line */
            void _on_doors_request(bool p_open, int64_t p_trainset_side);

        protected:
            void _register_commands() override;
            void _unregister_commands() override;
            /* The vehicle's door parts as its doors stand now: each locked where the lock or a
             * permit missing keeps it shut, and of doors the simulation works the position of its
             * side its channel's level - called by the implementation each step */
            void _doors_update();
            /* Its doors work by hand alone: opened and closed by passengers, of no power - each
             * door part stands as its channel does */
            bool _worked_by_hand() const;
            /* What a part's id names: a door, a step or a mirror, and its side and end */
            struct PartKind {
                    enum Kind : uint8_t { NONE, DOOR, STEP, MIRROR };
                    Kind kind = NONE;
                    RailVehicleController::Side side = RailVehicleController::SIDE_LEFT;
                    bool front = false;
            };
            /* The kind of a part's id, parsed once per id: the doors of every vehicle ask about
             * each of their parts on every step, and parsing the ids each time cost the hundreds
             * of vehicles of a scenery a part of a millisecond a frame */
            const PartKind &_part_kind(const StringName &p_id) const;
            /// _part_kind()'s, by the parts' ids
            mutable HashMap<StringName, PartKind> part_kinds;
            /* The side of a door of its id (door.left.0), false of no door's id */
            bool _door_side(const StringName &p_id, RailVehicleController::Side &p_side) const;
            /* The side of a word of an id (left, right), false of none */
            static bool _side_of(const String &p_word, RailVehicleController::Side &p_side);
            /* Where a step or a mirror part stands now, of its id (doorstep.left.0, mirror.front.left):
             * its side's step out, the mirror of the driven cab's end out; false of no such id */
            bool _moved_part_level(const StringName &p_id, double &p_level) const;
            /* A side of the vehicle as the trainset's, and back - the same, turned for a vehicle
             * reversed in its trainset */
            RailVehicleController::Side _trainset_side(RailVehicleController::Side p_side) const;
            /* The lowest and the highest level of the channels of a side's door parts; false of none */
            bool _door_parts_levels(RailVehicleController::Side p_side, double &p_lowest, double &p_highest) const;
            /* Every door part of a side set to a level, as a hand opening or closing them all does */
            void _door_parts_set_level(RailVehicleController::Side p_side, double p_level);

        public:
            /* Live state, read straight from the backend - nothing is stored. */
            virtual bool get_locked() const = 0;
            /* The selected door permit preset (Doors.permit_preset), 0-based */
            virtual int get_permit_preset() const = 0;
            virtual bool get_lock_enabled() const = 0;
            virtual bool get_step_enabled() const = 0;
            virtual int get_open_control() const = 0;
            virtual bool get_left_open() const = 0;
            virtual bool get_left_closed() const = 0;
            /* The door alone fully closed, its step whatever (is_door_closed, MOVER.h:965) */
            virtual bool get_left_door_closed() const = 0;
            virtual bool get_left_open_permit() const = 0;
            virtual bool get_left_local_open() const = 0;
            virtual bool get_left_remote_open() const = 0;
            virtual double get_left_position() const = 0;
            virtual double get_left_position_normalized() const = 0;
            virtual bool get_left_operating() const = 0;
            virtual double get_left_step_position() const = 0;
            virtual bool get_left_step_operating() const = 0;
            virtual bool get_right_open() const = 0;
            virtual bool get_right_closed() const = 0;
            virtual bool get_right_door_closed() const = 0;
            virtual bool get_right_open_permit() const = 0;
            virtual bool get_right_local_open() const = 0;
            virtual bool get_right_remote_open() const = 0;
            virtual double get_right_position() const = 0;
            virtual double get_right_position_normalized() const = 0;
            virtual bool get_right_operating() const = 0;
            virtual double get_right_step_position() const = 0;
            virtual bool get_right_step_operating() const = 0;
            /* The departure signal is given (DepartureSignal, Mover.cpp:7899) */
            virtual bool get_departure_signal() const = 0;
            /* The vehicle's door warning sounds: it has one, the signal is given and the low
             * voltage is there (DynObj.cpp:4768-4787) */
            virtual bool get_departure_signal_sounding() const = 0;
            /* The doors are worked only from the cab (Doors.remote_only, ChangeDoorControlMode) */
            virtual bool get_remote_only() const = 0;
            enum PermitLight {
                PERMIT_LIGHT_CONTINUOUS,
                PERMIT_LIGHT_FLASHING_ON_PERMISSION_WITH_STEP,
                PERMIT_LIGHT_FLASHING_ON_PERMISSION,
                PERMIT_LIGHT_FLASHING_ALWAYS
            };
            enum Voltage {
                VOLTAGE_AUTO,
                VOLTAGE_0,
                VOLTAGE_12,
                VOLTAGE_24,
                VOLTAGE_110,
            };
            enum Type {
                TYPE_SHIFT,
                TYPE_ROTATE,
                TYPE_FOLD,
                TYPE_PLUG,
            };
            enum PlatformType { PLATFORM_TYPE_SHIFT, PLATFORM_TYPE_ROTATE };
            enum Controls {
                CONTROLS_PASSENGER,
                CONTROLS_AUTOMATIC,
                CONTROLS_DRIVER,
                CONTROLS_CONDUCTOR,
                CONTROLS_MIXED,
            };
            virtual void permit_step(bool p_state) = 0;
            /* The side comes last, so a command binds it and takes the state (doors_left_permit) */
            virtual void permit_doors(bool p_state, RailVehicleController::Side p_side) = 0;
            virtual void operate_doors(bool p_state, RailVehicleController::Side p_side) = 0;
            /* The door handle of the vehicle itself, as a passenger or the guard works it - nothing
             * is sent along the trainset (OperateDoors(range_t::local), Driver.cpp:4340-4341) */
            virtual void operate_doors_locally(bool p_state, RailVehicleController::Side p_side) = 0;
            virtual void door_lock(bool p_state) = 0;
            virtual void door_remote_control(bool p_state) = 0;
            /* The departure signal given or taken back, along the trainset (signal_departure) */
            virtual void signal_departure(bool p_state) = 0;
            /* A request to open, or to close, a side's doors - a passenger's button - as the
             * vehicle's doors take it: what has to be done for them, e.g. the driver's permit */
            virtual void request_doors(bool p_open, RailVehicleController::Side p_side) = 0;
            virtual void next_permit_preset() = 0;
            virtual void previous_permit_preset() = 0;
            /* The cab mirrors: how far each side is unfolded, 0 folded .. 1 out */
            virtual double get_mirror_left_position() const = 0;
            virtual double get_mirror_right_position() const = 0;
            /* The mirrors are kept folded (MirrorForbidden, the cab's mirrors_sw: - Train.cpp:7726) */
            virtual bool get_mirrors_forbidden() const = 0;
            virtual void forbid_mirrors(bool p_state) = 0;

        private:
            Type type = Type::TYPE_ROTATE;
            Controls open_method = Controls::CONTROLS_PASSENGER;
            Controls close_method = Controls::CONTROLS_PASSENGER;
            float open_time = -1.0f;
            float open_speed = 1.0f;
            float close_speed = 1.0f;
            /* DoorMaxShiftL/R=, DoorMaxShiftPlug= absent: no movement (range, range_out, MOVER.h:1434-1435) */
            float max_shift = 0.0f;
            Voltage voltage = Voltage::VOLTAGE_AUTO;
            bool close_warning = false;
            bool close_auto_close_warning = false;
            float close_delay = 0.0f;
            float open_delay = 0.0f;
            float open_with_permit = -1.0f;
            bool has_lock = false;
            float max_shift_plug = 0.0f;
            Array permit_list;
            int permit_default = 1;
            bool close_auto_close_remote = false;
            float close_auto_close_velocity = -1.0f;
            double platform_max_speed = 0.0;
            float platform_max_shift = 0.0f;
            float platform_speed = 0.5f;
            double mirror_max_shift = 90.0;
            double mirror_close_velocity = 5.0;
            bool permit_required = false;
            PermitLight permit_light_blinking = PermitLight::PERMIT_LIGHT_CONTINUOUS;
            PlatformType platform_type = PlatformType::PLATFORM_TYPE_ROTATE;
            RailVehicleController::Side side = RailVehicleController::SIDE_LEFT;

        public:
            MAKE_GS_NR(Type, type);
            MAKE_GS_NR(Controls, open_method);
            MAKE_GS_NR(Controls, close_method);
            MAKE_GS(float, open_time);
            MAKE_GS(float, open_speed);
            MAKE_GS(float, close_speed);
            MAKE_GS(float, max_shift);
            MAKE_GS_NR(Voltage, voltage);
            MAKE_GS(bool, close_warning);
            MAKE_GS(bool, close_auto_close_warning);
            MAKE_GS(float, close_delay);
            MAKE_GS(float, open_delay);
            MAKE_GS(float, open_with_permit);
            MAKE_GS(bool, has_lock);
            MAKE_GS(float, max_shift_plug);
            MAKE_GS(Array, permit_list);
            MAKE_GS(int, permit_default);
            MAKE_GS(bool, close_auto_close_remote);
            MAKE_GS(float, close_auto_close_velocity);
            MAKE_GS(double, platform_max_speed);
            MAKE_GS(float, platform_max_shift);
            MAKE_GS(float, platform_speed);
            MAKE_GS(double, mirror_max_shift);
            MAKE_GS(double, mirror_close_velocity);
            MAKE_GS(bool, permit_required);
            MAKE_GS_NR(PermitLight, permit_light_blinking);
            MAKE_GS_NR(PlatformType, platform_type);
            MAKE_GS_NR(RailVehicleController::Side, side);
    };
} // namespace godot

VARIANT_ENUM_CAST(RailVehicleDoors::PermitLight)
VARIANT_ENUM_CAST(RailVehicleDoors::PlatformType)
VARIANT_ENUM_CAST(RailVehicleDoors::Controls)
VARIANT_ENUM_CAST(RailVehicleDoors::Voltage)
VARIANT_ENUM_CAST(RailVehicleDoors::Type)
