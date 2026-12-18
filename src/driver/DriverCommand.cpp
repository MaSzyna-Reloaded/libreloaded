#include "DriverCommand.hpp"
#include <godot_cpp/core/class_db.hpp>

namespace godot {
    void DriverCommand::_bind_methods() {
        ClassDB::bind_static_method(
                "DriverCommand", D_METHOD("create", "command", "value1", "value2"), &DriverCommand::create);
        ClassDB::bind_static_method(
                "DriverCommand", D_METHOD("create_from", "command", "value1", "value2", "origin"),
                &DriverCommand::create_from);
        ClassDB::bind_method(D_METHOD("get_command"), &DriverCommand::get_command);
        ClassDB::bind_method(D_METHOD("get_value1"), &DriverCommand::get_value1);
        ClassDB::bind_method(D_METHOD("get_value2"), &DriverCommand::get_value2);
        ClassDB::bind_method(D_METHOD("has_origin"), &DriverCommand::has_origin);
        ClassDB::bind_method(D_METHOD("get_origin"), &DriverCommand::get_origin);
    }

    Ref<DriverCommand> DriverCommand::create(const String &p_command, const double p_value1, const double p_value2) {
        Ref<DriverCommand> result;
        result.instantiate();
        result->command = p_command;
        result->value1 = p_value1;
        result->value2 = p_value2;
        return result;
    }

    Ref<DriverCommand> DriverCommand::create_from(
            const String &p_command, const double p_value1, const double p_value2, const Vector3 &p_origin) {
        Ref<DriverCommand> result = create(p_command, p_value1, p_value2);
        result->from_origin = true;
        result->origin = p_origin;
        return result;
    }

    String DriverCommand::get_command() const {
        return command;
    }

    double DriverCommand::get_value1() const {
        return value1;
    }

    double DriverCommand::get_value2() const {
        return value2;
    }

    bool DriverCommand::has_origin() const {
        return from_origin;
    }

    Vector3 DriverCommand::get_origin() const {
        return origin;
    }
} // namespace godot
