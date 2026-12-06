#pragma once

#include <godot_cpp/classes/geometry_instance3d.hpp>
#include <godot_cpp/classes/gltf_document_extension.hpp>
#include <godot_cpp/classes/gltf_state.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node3d.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/templates/vector.hpp>

namespace godot {
    /* A glTF model's levels of detail (MSFT_lod), which Godot reads none of: a node's lower level - a
     * node of no scene - put under it where it stands, the level's meshes drawn from the distance the
     * node names on (its extras' lod_distances_m, else of its MSFT_screencoverage), the node's own up to
     * it, so a part posed carries its lower level (levels_set()). The nodes of levels listed on the
     * scene's root (LEVELS_META), for an editor to show them and set their distances anew.
     * Registered with GLTFDocument as the library starts, like GltfLightUnits. */
    class GltfLevelsOfDetail : public GLTFDocumentExtension {
            GDCLASS(GltfLevelsOfDetail, GLTFDocumentExtension)

            static PackedInt32Array lower_levels(const Variant &p_node);
            static void levels_place(
                    const HashMap<int, Node3D *> &p_made, Node *p_root, int p_index, const Dictionary &p_node,
                    Dictionary &p_levels);
            static double
            level_distance(const Array &p_distances, const Dictionary &p_extras, Node3D *p_node, int p_number);
            static Vector<GeometryInstance3D *> geometries(Node *p_level, const Vector<Node3D *> &p_levels);
            static Node3D *turning(Node *p_geometry, Node *p_detailed);
            static Vector3 still_middle(Node *p_geometry, Node *p_detailed, const Vector3 &p_middle);
            static AABB drawn_box(GeometryInstance3D *p_geometry, Node *p_frame);
            static Transform3D frame_of(Node *p_node, Node *p_ancestor);

        protected:
            static void _bind_methods();

        public:
            static constexpr const char *EXTENSION = "MSFT_lod";
            static constexpr const char *IDS_KEY = "ids";
            /// The node's extras: the distances its levels are drawn from on [m], the margin they switch
            /// within [m], the screen's share below which each gives way to the next (MSFT_lod's own)
            static constexpr const char *DISTANCES_KEY = "lod_distances_m";
            static constexpr const char *HYSTERESIS_KEY = "lod_hysteresis_m";
            static constexpr const char *SCREEN_COVERAGE_KEY = "MSFT_screencoverage";
            /// The metadata of the scene's root its nodes of levels are listed in, by their paths from the
            /// root: each its glTF node (LEVEL_NODE), its lower levels' nodes under it, by their names
            /// (LEVEL_NAMES), the distances each gives way to the next from [m] and the margin they switch
            /// within [m] the model gives (LEVEL_DISTANCES, LEVEL_HYSTERESIS), the middle of its own meshes
            /// in the root's frame (LEVEL_CENTER) - where a distance to it is measured from - and the
            /// triangles of each level's meshes, its own first (LEVEL_TRIANGLES)
            static constexpr const char *LEVELS_META = "gltf_levels";
            static constexpr const char *LEVEL_NODE = "node";
            static constexpr const char *LEVEL_NAMES = "levels";
            static constexpr const char *LEVEL_DISTANCES = "distances";
            static constexpr const char *LEVEL_HYSTERESIS = "hysteresis";
            static constexpr const char *LEVEL_CENTER = "center";
            static constexpr const char *LEVEL_TRIANGLES = "triangles";
            /// The field of view a level's distance is taken of its screen coverage for [deg]: the
            /// camera's default
            static constexpr double COVERAGE_FOV_DEGREES = 75.0;

            /// A node's levels drawn from the distances given, as Godot's HLOD draws them (one level at a
            /// time, never none and never two, whatever moves in a level)
            static void levels_set(
                    Node3D *p_detailed, const PackedStringArray &p_levels, const PackedFloat64Array &p_distances,
                    double p_hysteresis);
            /// The nodes of levels of a scene made of a glTF model, listed on its root (LEVELS_META); none
            /// of a model of none
            static Dictionary levels_get(Node *p_root);
            /// The triangles of a mesh's surfaces of triangles, as its file has them
            static int64_t mesh_triangles(const Ref<Mesh> &p_mesh);

            PackedStringArray _get_supported_extensions() override;
            Error _import_post_parse(const Ref<GLTFState> &p_state) override;
            Error _import_post(const Ref<GLTFState> &p_state, Node *p_root) override;
    };
} // namespace godot
