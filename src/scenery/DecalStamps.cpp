#include "DecalStamps.hpp"

namespace godot {
    void DecalStamps::_bind_methods() {
        BIND_PROPERTY(DecalStamps, Variant::DICTIONARY, stamps);
    }
} // namespace godot
