#include "DecalData.hpp"

namespace godot {
    void DecalData::_bind_methods() {
        BIND_PROPERTY(DecalData, Variant::STRING_NAME, stamp);
        BIND_PROPERTY(DecalData, Variant::VECTOR3, position);
        BIND_PROPERTY(DecalData, Variant::VECTOR3, rotation);
        BIND_PROPERTY(DecalData, Variant::VECTOR3, size);
        BIND_PROPERTY(DecalData, Variant::COLOR, modulate);
        BIND_PROPERTY(DecalData, Variant::FLOAT, albedo_mix);
        BIND_PROPERTY(DecalData, Variant::FLOAT, normal_fade);
        BIND_PROPERTY(DecalData, Variant::FLOAT, upper_fade);
        BIND_PROPERTY(DecalData, Variant::FLOAT, lower_fade);
        BIND_PROPERTY(DecalData, Variant::FLOAT, range_max);
        ClassDB::bind_method(D_METHOD("translated", "offset"), &DecalData::translated);
    }

    Ref<DecalData> DecalData::translated(const Vector3 &p_offset) const {
        Ref<DecalData> moved = duplicate();
        moved->position = position + p_offset;
        return moved;
    }
} // namespace godot
