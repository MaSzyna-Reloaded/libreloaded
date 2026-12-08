#pragma once

#include <godot_cpp/classes/gltf_document_extension.hpp>
#include <godot_cpp/classes/gltf_state.hpp>
#include <godot_cpp/classes/node.hpp>

namespace godot {
    /* A glTF model's clips' extras (animation.extras), which Godot reads none of: each clip's kept on
     * its Animation as its metadata EXTRAS_META, as Godot keeps a node's and a material's - its
     * semantic_id and its playback by a channel (the model format's 4.9), which a backend plays the
     * clip by. Registered with GLTFDocument as the library starts, like GltfLightUnits. */
    class GltfAnimationExtras : public GLTFDocumentExtension {
            GDCLASS(GltfAnimationExtras, GLTFDocumentExtension)

        protected:
            static void _bind_methods();

        public:
            /// The metadata of an Animation its clip's extras are kept in
            static constexpr const char *EXTRAS_META = "extras";

            Error _import_post(const Ref<GLTFState> &p_state, Node *p_root) override;
    };
} // namespace godot
