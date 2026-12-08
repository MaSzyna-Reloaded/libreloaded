#include "rendering/GltfMaterialsVariants.hpp"

#include <godot_cpp/classes/gltf_mesh.hpp>
#include <godot_cpp/classes/importer_mesh.hpp>
#include <godot_cpp/classes/material.hpp>

namespace godot {
    static const char *const EXTENSIONS_KEY = "extensions";
    static const char *const VARIANTS_KEY = "variants";
    static const char *const NAME_KEY = "name";
    static const char *const MESHES_KEY = "meshes";
    static const char *const PRIMITIVES_KEY = "primitives";
    static const char *const MAPPINGS_KEY = "mappings";
    static const char *const MATERIAL_KEY = "material";

    /* The names of the model's variants, in their order */
    static PackedStringArray names_of(const Dictionary &p_json) {
        const Dictionary extensions = p_json.get(EXTENSIONS_KEY, Dictionary());
        const Dictionary root = extensions.get(GltfMaterialsVariants::EXTENSION, Dictionary());
        PackedStringArray names;
        for (const Variant &variant: Array(root.get(VARIANTS_KEY, Array()))) {
            names.push_back(Dictionary(variant).get(NAME_KEY, String()));
        }
        return names;
    }

    void GltfMaterialsVariants::_bind_methods() {}

    PackedStringArray GltfMaterialsVariants::_get_supported_extensions() {
        return PackedStringArray({EXTENSION});
    }

    /* The materials of the node's mesh's surfaces of each variant, its surfaces its primitives in
     * their order; a mesh of primitives Godot made no surface of (left out of the order) keeps none */
    Error GltfMaterialsVariants::_import_node(
            const Ref<GLTFState> &p_state, const Ref<GLTFNode> &p_gltf_node, const Dictionary & /* p_json */,
            Node *p_node) {
        const int64_t mesh_index = p_gltf_node->get_mesh();
        const Dictionary json = p_state->get_json();
        const Array meshes_json = json.get(MESHES_KEY, Array());
        const TypedArray<GLTFMesh> meshes = p_state->get_meshes();
        if (mesh_index < 0 || mesh_index >= meshes.size() || mesh_index >= meshes_json.size()) {
            return OK;
        }
        const PackedStringArray names = names_of(json);
        const Ref<ImporterMesh> mesh = Ref<GLTFMesh>(meshes[mesh_index])->get_mesh();
        const Array primitives = Dictionary(meshes_json[mesh_index]).get(PRIMITIVES_KEY, Array());
        if (names.is_empty() || mesh.is_null() || mesh->get_surface_count() != primitives.size()) {
            return OK;
        }
        const TypedArray<Material> materials = p_state->get_materials();
        Dictionary variants;
        for (int64_t surface = 0; surface < primitives.size(); ++surface) {
            const Dictionary extensions = Dictionary(primitives[surface]).get(EXTENSIONS_KEY, Dictionary());
            const Dictionary own = extensions.get(EXTENSION, Dictionary());
            for (const Variant &item: Array(own.get(MAPPINGS_KEY, Array()))) {
                const Dictionary mapping = item;
                const int64_t material = mapping.get(MATERIAL_KEY, -1);
                if (material < 0 || material >= materials.size()) {
                    continue;
                }
                for (const Variant &variant: Array(mapping.get(VARIANTS_KEY, Array()))) {
                    const int64_t at = variant;
                    if (at < 0 || at >= names.size()) {
                        continue;
                    }
                    Dictionary surfaces = variants.get(names[at], Dictionary());
                    surfaces[surface] = materials[material];
                    variants[names[at]] = surfaces;
                }
            }
        }
        if (!variants.is_empty()) {
            p_node->set_meta(VARIANTS_META, variants);
        }
        return OK;
    }

    Error GltfMaterialsVariants::_import_post(const Ref<GLTFState> &p_state, Node *p_root) {
        const PackedStringArray names = names_of(p_state->get_json());
        if (!names.is_empty()) {
            p_root->set_meta(PAINTINGS_META, names);
        }
        return OK;
    }
} // namespace godot
