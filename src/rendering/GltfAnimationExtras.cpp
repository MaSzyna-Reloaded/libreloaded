#include "rendering/GltfAnimationExtras.hpp"

#include <godot_cpp/classes/animation.hpp>
#include <godot_cpp/classes/animation_player.hpp>
#include <godot_cpp/classes/gltf_animation.hpp>

namespace godot {
    namespace {
        const char *const ANIMATIONS_KEY = "animations";
        const char *const EXTRAS_KEY = "extras";
    } // namespace

    void GltfAnimationExtras::_bind_methods() {}

    /* Each clip's extras on its Animation, found by its name in the scene's players */
    Error GltfAnimationExtras::_import_post(const Ref<GLTFState> &p_state, Node *p_root) {
        const Array animations = p_state->get_json().get(ANIMATIONS_KEY, Array());
        const TypedArray<GLTFAnimation> made = p_state->get_animations();
        const TypedArray<Node> players = p_root->find_children("*", "AnimationPlayer", true, false);
        for (int index = 0; index < animations.size() && index < made.size(); ++index) {
            const Variant extras = Dictionary(animations[index]).get(EXTRAS_KEY, Variant());
            if (extras.get_type() != Variant::DICTIONARY) {
                continue;
            }
            const StringName name = Ref<GLTFAnimation>(made[index])->get_name();
            for (int player = 0; player < players.size(); ++player) {
                const AnimationPlayer *found = Object::cast_to<AnimationPlayer>(players[player]);
                if (found != nullptr && found->has_animation(name)) {
                    found->get_animation(name)->set_meta(EXTRAS_META, extras);
                }
            }
        }
        return OK;
    }
} // namespace godot
