#pragma once

#include <godot_cpp/classes/gltf_document_extension.hpp>
#include <godot_cpp/classes/gltf_node.hpp>
#include <godot_cpp/classes/gltf_state.hpp>
#include <godot_cpp/classes/node.hpp>

namespace godot {
    /* A glTF model's material variants (KHR_materials_variants), which Godot reads none of - its
     * paintings: each mesh's node keeps the material of each of its mesh's surfaces in each variant,
     * by the variant's name, as its metadata VARIANTS_META ({variant: {surface: Material}}), and the scene's
     * root the variants' names in their order (PAINTINGS_META). A backend draws an instance in one of
     * them (ModelRenderingServer.instance_set_painting()). Registered with GLTFDocument as the library
     * starts, like GltfLightUnits. */
    class GltfMaterialsVariants : public GLTFDocumentExtension {
            GDCLASS(GltfMaterialsVariants, GLTFDocumentExtension)

        protected:
            static void _bind_methods();

        public:
            static constexpr const char *EXTENSION = "KHR_materials_variants";
            /// The metadata of a mesh's node its surfaces' materials of each variant are kept in
            static constexpr const char *VARIANTS_META = "materials_variants";
            /// The metadata of the scene's root the variants' names are kept in
            static constexpr const char *PAINTINGS_META = "paintings";

            PackedStringArray _get_supported_extensions() override;
            Error _import_node(
                    const Ref<GLTFState> &p_state, const Ref<GLTFNode> &p_gltf_node, const Dictionary &p_json,
                    Node *p_node) override;
            Error _import_post(const Ref<GLTFState> &p_state, Node *p_root) override;
    };
} // namespace godot
