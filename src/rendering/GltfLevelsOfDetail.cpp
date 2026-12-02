#include "rendering/GltfLevelsOfDetail.hpp"

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/gltf_node.hpp>
#include <godot_cpp/classes/mesh_instance3d.hpp>
#include <godot_cpp/classes/skin.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/templates/hash_map.hpp>

namespace godot {
    namespace {
        const char *const EXTENSIONS_KEY = "extensions";
        const char *const EXTRAS_KEY = "extras";
        const char *const NODES_KEY = "nodes";
        /* A node's extras as Godot's glTF reading keeps them, and the key of them turning it by a channel
         * (the model format's rotation_control) and its axis */
        const char *const NODE_EXTRAS_META = "extras";
        const char *const ROTATION_CONTROL_KEY = "rotation_control";
        const char *const ROTATION_AXIS_KEY = "axis";
        constexpr int AXIS_COMPONENTS = 3;
        /* The metadata a node made is told of its glTF node by while the scene is made: Godot replaces
         * the nodes of meshes it makes first (GLTFState.get_scene_node() keeps those), keeping their
         * metadata */
        const char *const NODE_INDEX_META = "gltf_lod_node_index";
        /* The vertices of a triangle */
        constexpr int TRIANGLE_VERTICES = 3;
    } // namespace

    void GltfLevelsOfDetail::_bind_methods() {
        ClassDB::bind_static_method(
                "GltfLevelsOfDetail", D_METHOD("levels_set", "detailed", "levels", "distances", "hysteresis"),
                &GltfLevelsOfDetail::levels_set);
        ClassDB::bind_static_method(
                "GltfLevelsOfDetail", D_METHOD("mesh_triangles", "mesh"), &GltfLevelsOfDetail::mesh_triangles);
        ClassDB::bind_static_method(
                "GltfLevelsOfDetail", D_METHOD("levels_get", "root"), &GltfLevelsOfDetail::levels_get);
    }

    Dictionary GltfLevelsOfDetail::levels_get(Node *p_root) {
        ERR_FAIL_NULL_V(p_root, Dictionary());
        return p_root->get_meta(LEVELS_META, Dictionary());
    }

    PackedStringArray GltfLevelsOfDetail::_get_supported_extensions() {
        return PackedStringArray({EXTENSION});
    }

    /* The lower levels made with the scene under their nodes, where they stand as the node does - a
     * level of no scene of its own, or a child of another node, taken from where it was - each glTF node
     * told of its index, for its node to be found once made */
    Error GltfLevelsOfDetail::_import_post_parse(const Ref<GLTFState> &p_state) {
        const Array nodes = p_state->get_json().get(NODES_KEY, Array());
        const TypedArray<GLTFNode> gltf_nodes = p_state->get_nodes();
        PackedInt32Array roots = p_state->get_root_nodes();
        bool any = false;
        for (int index = 0; index < nodes.size() && index < gltf_nodes.size(); ++index) {
            const Ref<GLTFNode> detailed = gltf_nodes[index];
            for (const int32_t lower: lower_levels(nodes[index])) {
                if (lower < 0 || lower >= gltf_nodes.size() || lower == index) {
                    continue;
                }
                any = true;
                const Ref<GLTFNode> level = gltf_nodes[lower];
                const int32_t parent = level->get_parent();
                if (parent >= 0) {
                    const Ref<GLTFNode> before = gltf_nodes[parent];
                    PackedInt32Array children = before->get_children();
                    children.erase(lower);
                    before->set_children(children);
                } else {
                    roots.erase(lower);
                }
                level->set_xform(detailed->get_xform().affine_inverse() * level->get_xform());
                level->set_parent(index);
                detailed->append_child_index(lower);
            }
        }
        if (!any) {
            return OK;
        }
        p_state->set_root_nodes(roots);
        for (int index = 0; index < gltf_nodes.size(); ++index) {
            Ref<GLTFNode>(gltf_nodes[index])->set_meta(NODE_INDEX_META, index);
        }
        return OK;
    }

    /* Each node's lower levels put under it, drawn from their distances, the nodes of levels listed on
     * the root */
    Error GltfLevelsOfDetail::_import_post(const Ref<GLTFState> &p_state, Node *p_root) {
        HashMap<int, Node3D *> made;
        Vector<Node *> stack;
        stack.push_back(p_root);
        while (!stack.is_empty()) {
            Node *found = stack[stack.size() - 1];
            stack.remove_at(stack.size() - 1);
            if (found->has_meta(NODE_INDEX_META)) {
                Node3D *spatial = Object::cast_to<Node3D>(found);
                if (spatial != nullptr) {
                    made[int(found->get_meta(NODE_INDEX_META))] = spatial;
                }
                found->remove_meta(NODE_INDEX_META);
            }
            for (int child = 0; child < found->get_child_count(); ++child) {
                stack.push_back(found->get_child(child));
            }
        }
        if (made.is_empty()) {
            return OK;
        }
        const Array nodes = p_state->get_json().get(NODES_KEY, Array());
        Dictionary levels;
        for (int index = 0; index < nodes.size(); ++index) {
            if (nodes[index].get_type() == Variant::DICTIONARY) {
                levels_place(made, p_root, index, nodes[index], levels);
            }
        }
        if (!levels.is_empty()) {
            p_root->set_meta(LEVELS_META, levels);
        }
        return OK;
    }

    /* A glTF node's lower levels of detail, by their nodes; none of a node of none */
    PackedInt32Array GltfLevelsOfDetail::lower_levels(const Variant &p_node) {
        if (p_node.get_type() != Variant::DICTIONARY) {
            return {};
        }
        const Variant extensions = Dictionary(p_node).get(EXTENSIONS_KEY, Variant());
        if (extensions.get_type() != Variant::DICTIONARY) {
            return {};
        }
        const Variant lod = Dictionary(extensions).get(EXTENSION, Variant());
        if (lod.get_type() != Variant::DICTIONARY) {
            return {};
        }
        return PackedInt32Array(Dictionary(lod).get(IDS_KEY, Array()));
    }

    /* The lower levels of the node of `p_index` - of the nodes made, by their glTF nodes, made under it
     * (_import_post_parse()) - drawn from the distances the model gives (levels_set()); listed in
     * `p_levels` by the node's path from the root */
    void GltfLevelsOfDetail::levels_place(
            const HashMap<int, Node3D *> &p_made, Node *p_root, const int p_index, const Dictionary &p_node,
            Dictionary &p_levels) {
        const PackedInt32Array lowers = lower_levels(p_node);
        Node3D *const *detailed_found = p_made.getptr(p_index);
        if (lowers.is_empty() || detailed_found == nullptr) {
            return;
        }
        Node3D *detailed = *detailed_found;
        const Variant extras_data = p_node.get(EXTRAS_KEY, Variant());
        const Dictionary extras =
                extras_data.get_type() == Variant::DICTIONARY ? Dictionary(extras_data) : Dictionary();
        PackedStringArray names;
        for (const int32_t lower: lowers) {
            Node3D *const *level_found = p_made.getptr(lower);
            if (level_found == nullptr) {
                continue;
            }
            names.push_back((*level_found)->get_name());
        }
        PackedFloat64Array distances;
        const Array given = extras.get(DISTANCES_KEY, Array());
        for (int number = 0; number < names.size(); ++number) {
            distances.push_back(level_distance(given, extras, detailed, number));
        }
        const double hysteresis = extras.get(HYSTERESIS_KEY, 0.0);
        levels_set(detailed, names, distances, hysteresis);
        // the middle of the node's own meshes, in the root's frame
        Vector<Node3D *> made_levels;
        made_levels.push_back(detailed);
        for (const String &name: names) {
            made_levels.push_back(Object::cast_to<Node3D>(detailed->get_node_or_null(NodePath(name))));
        }
        AABB box;
        for (GeometryInstance3D *geometry: geometries(detailed, made_levels)) {
            const AABB placed = frame_of(geometry, p_root).xform(geometry->get_aabb());
            box = box.has_volume() ? box.merge(placed) : placed;
        }
        PackedInt64Array triangles;
        for (Node3D *level: made_levels) {
            int64_t count = 0;
            for (GeometryInstance3D *geometry: geometries(level, made_levels)) {
                const MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(geometry);
                count += mesh != nullptr ? mesh_triangles(mesh->get_mesh()) : 0;
            }
            triangles.push_back(count);
        }
        Dictionary listed;
        listed[LEVEL_NODE] = p_index;
        listed[LEVEL_NAMES] = names;
        listed[LEVEL_DISTANCES] = distances;
        listed[LEVEL_HYSTERESIS] = hysteresis;
        listed[LEVEL_CENTER] = box.has_volume() ? box.get_center() : frame_of(detailed, p_root).origin;
        listed[LEVEL_TRIANGLES] = triangles;
        p_levels[String(p_root->get_path_to(detailed))] = listed;
    }

    int64_t GltfLevelsOfDetail::mesh_triangles(const Ref<Mesh> &p_mesh) {
        if (p_mesh.is_null()) {
            return 0;
        }
        const Ref<ArrayMesh> array_mesh = p_mesh;
        if (array_mesh.is_null()) {
            return p_mesh->get_faces().size() / TRIANGLE_VERTICES;
        }
        int64_t count = 0;
        for (int surface = 0; surface < array_mesh->get_surface_count(); ++surface) {
            if (array_mesh->surface_get_primitive_type(surface) == Mesh::PRIMITIVE_TRIANGLES) {
                const int64_t indices = array_mesh->surface_get_array_index_len(surface);
                count += (indices > 0 ? indices : array_mesh->surface_get_array_len(surface)) / TRIANGLE_VERTICES;
            }
        }
        return count;
    }

    /* A node's levels drawn from the distances given, as Godot's HLOD draws them: each lower level's node
     * under it by its name in `p_levels`, its meshes from its distance on; every mesh of a level but the
     * last, and the node's own meshes, shown only while its own part of the next level (of its name and
     * that level's ending, Axle_1 of Axle_1_LOD1) is hidden for the camera being nearer than its distance
     * (visibility_parent) - the two measured from one point, turning alike - else while the next level's
     * anchor is, a mesh of it none turns, or its first: one level drawn at a time, never none and never
     * two, whatever moves in a level. The node's own mesh - a lower level under it, hidden with it as a
     * parent would be - ends at the first distance itself. Each mesh is given a box (custom_aabb) of the
     * middle of the node's meshes, its distance measured from there, a level of many meshes switching
     * whole - of a mesh turned by a channel, about the still point of its turn (still_middle()). The
     * margin (`p_hysteresis`) is not drawn: Godot's margin of no fading leaves a model built anew with
     * the camera in it of neither level, and its fading draws both, each half seen through */
    void GltfLevelsOfDetail::levels_set(
            Node3D *p_detailed, const PackedStringArray &p_levels, const PackedFloat64Array &p_distances,
            const double /* p_hysteresis */) {
        ERR_FAIL_NULL(p_detailed);
        Vector<Node3D *> made;
        made.push_back(p_detailed);
        for (const String &name: p_levels) {
            Node3D *level = Object::cast_to<Node3D>(p_detailed->get_node_or_null(NodePath(name)));
            if (level != nullptr) {
                made.push_back(level);
            }
        }
        // the middle of the node's own meshes, in its frame
        AABB box;
        for (GeometryInstance3D *geometry: geometries(p_detailed, made)) {
            const AABB placed = drawn_box(geometry, p_detailed);
            box = box.has_volume() ? box.merge(placed) : placed;
        }
        const Vector3 middle = box.get_center();
        // each level's anchor: a mesh of it none turns, else its first, and each level's names' ending
        // past the node's own (Axle_1 of Axle_1_LOD1 in Running_Gear_LOD1)
        Vector<GeometryInstance3D *> anchors;
        PackedStringArray endings;
        const String detailed_name = p_detailed->get_name();
        for (Node3D *level: made) {
            const Vector<GeometryInstance3D *> level_geometries = geometries(level, made);
            GeometryInstance3D *anchor = level_geometries.is_empty() ? nullptr : level_geometries[0];
            for (GeometryInstance3D *geometry: level_geometries) {
                if (turning(geometry, p_detailed) == nullptr) {
                    anchor = geometry;
                    break;
                }
            }
            anchors.push_back(anchor);
            const String level_name = level->get_name();
            endings.push_back(level_name.begins_with(detailed_name) ? level_name.trim_prefix(detailed_name) : String());
        }
        for (int number = 0; number < made.size(); ++number) {
            const double begin = number > 0 && number - 1 < p_distances.size() ? p_distances[number - 1] : 0.0;
            Node3D *lower = number + 1 < made.size() ? made[number + 1] : nullptr;
            for (GeometryInstance3D *geometry: geometries(made[number], made)) {
                // the mesh's own box grown about the node's middle, as the geometry stands
                const AABB own = drawn_box(geometry, geometry);
                const Vector3 center = frame_of(geometry, p_detailed)
                                               .affine_inverse()
                                               .xform(still_middle(geometry, p_detailed, middle));
                const Vector3 reach = (own.position - center).abs().max((own.get_end() - center).abs());
                geometry->set_custom_aabb(AABB(center - reach, reach * 2.0));
                geometry->set_visibility_range_begin(static_cast<float>(begin));
                geometry->set_visibility_range_begin_margin(0.0F);
                geometry->set_visibility_range_end(0.0F);
                geometry->set_visibility_range_end_margin(0.0F);
                geometry->set_visibility_range_fade_mode(GeometryInstance3D::VISIBILITY_RANGE_FADE_DISABLED);
                geometry->set_visibility_parent(NodePath());
                if (lower == nullptr) {
                    continue;
                }
                // the node's own mesh holds the lower levels: a parent of it would be theirs too
                if (geometry == p_detailed) {
                    geometry->set_visibility_range_end(
                            static_cast<float>(number < p_distances.size() ? p_distances[number] : 0.0));
                    continue;
                }
                // shown while its own part of the lower level is hidden for being near - the two measured
                // from one point, as they turn alike - else while the lower level's anchor is
                const String counterpart =
                        String(geometry->get_name()).trim_suffix(endings[number]) + endings[number + 1];
                GeometryInstance3D *parent =
                        String(lower->get_name()) == counterpart
                                ? Object::cast_to<GeometryInstance3D>(lower)
                                : Object::cast_to<GeometryInstance3D>(lower->find_child(counterpart, true, false));
                if (parent == nullptr || endings[number + 1].is_empty()) {
                    parent = anchors[number + 1];
                }
                if (parent != nullptr) {
                    geometry->set_visibility_parent(geometry->get_path_to(parent));
                }
            }
        }
    }

    /* The distance the level of `p_number` gives way to the next from [m]: the extras' own, else of its
     * screen coverage for the size of the node */
    double GltfLevelsOfDetail::level_distance(
            const Array &p_distances, const Dictionary &p_extras, Node3D *p_node, const int p_number) {
        if (p_number < p_distances.size()) {
            return p_distances[p_number];
        }
        const Array coverage = p_extras.get(SCREEN_COVERAGE_KEY, Array());
        if (p_number >= coverage.size() || double(coverage[p_number]) <= 0.0) {
            return 0.0;
        }
        double size = 0.0;
        for (GeometryInstance3D *geometry: geometries(p_node, Vector<Node3D *>())) {
            size = MAX(size, static_cast<double>(geometry->get_aabb().get_longest_axis_size()));
        }
        return size / (2.0 * double(coverage[p_number]) * Math::tan(Math::deg_to_rad(COVERAGE_FOV_DEGREES) / 2.0));
    }

    /* The meshes of a level's tree, none of the other levels put under it */
    Vector<GeometryInstance3D *> GltfLevelsOfDetail::geometries(Node *p_level, const Vector<Node3D *> &p_levels) {
        Vector<GeometryInstance3D *> found;
        GeometryInstance3D *geometry = Object::cast_to<GeometryInstance3D>(p_level);
        if (geometry != nullptr) {
            found.push_back(geometry);
        }
        for (int index = 0; index < p_level->get_child_count(); ++index) {
            Node *child = p_level->get_child(index);
            const Node3D *spatial = Object::cast_to<Node3D>(child);
            if (spatial == nullptr || !p_levels.has(const_cast<Node3D *>(spatial))) {
                found.append_array(geometries(child, p_levels));
            }
        }
        return found;
    }

    /* The node above `p_geometry`, under `p_detailed`, nearest `p_detailed` that its channel turns (its
     * rotation_control); null of a mesh none turns */
    Node3D *GltfLevelsOfDetail::turning(Node *p_geometry, Node *p_detailed) {
        Node3D *turned = nullptr;
        Node *node = p_geometry;
        while (node != nullptr && node != p_detailed) {
            const Variant extras = node->has_meta(NODE_EXTRAS_META) ? node->get_meta(NODE_EXTRAS_META) : Variant();
            if (Object::cast_to<Node3D>(node) != nullptr && extras.get_type() == Variant::DICTIONARY &&
                Dictionary(extras).get(ROTATION_CONTROL_KEY, Variant()).get_type() == Variant::DICTIONARY) {
                turned = Object::cast_to<Node3D>(node);
            }
            node = node->get_parent();
        }
        return turned;
    }

    /* The point of `p_middle` (in the frame of `p_detailed`) that stays where it is as the nodes above
     * `p_geometry` turn by their channels: on the axis of the one nearest `p_detailed` (its
     * rotation_control), nearest `p_middle`; `p_middle` itself of a mesh none turns */
    Vector3 GltfLevelsOfDetail::still_middle(Node *p_geometry, Node *p_detailed, const Vector3 &p_middle) {
        Node3D *turned = turning(p_geometry, p_detailed);
        if (turned == nullptr) {
            return p_middle;
        }
        const Array axis_data =
                Dictionary(Dictionary(turned->get_meta(NODE_EXTRAS_META)).get(ROTATION_CONTROL_KEY, Dictionary()))
                        .get(ROTATION_AXIS_KEY, Array());
        if (axis_data.size() != AXIS_COMPONENTS) {
            return p_middle;
        }
        const Transform3D frame = frame_of(turned, p_detailed);
        const Vector3 axis = frame.basis.xform(Vector3(axis_data[0], axis_data[1], axis_data[2])).normalized();
        return frame.origin + axis * axis.dot(p_middle - frame.origin);
    }

    /* The box of a mesh as it is drawn, in the frame of `p_frame` (itself or an ancestor of it): a skinned
     * mesh's vertices stand in its scene root's frame, its bones placing them, whatever nodes are above
     * it (glTF's skins) - not in its own frame as any other mesh's */
    AABB GltfLevelsOfDetail::drawn_box(GeometryInstance3D *p_geometry, Node *p_frame) {
        const MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(p_geometry);
        if (mesh == nullptr || mesh->get_skin().is_null()) {
            return frame_of(p_geometry, p_frame).xform(p_geometry->get_aabb());
        }
        Node *root = p_frame;
        while (root->get_parent() != nullptr) {
            root = root->get_parent();
        }
        return frame_of(p_frame, root).affine_inverse().xform(p_geometry->get_aabb());
    }

    /* Where a node stands in the frame of an ancestor of it, of a scene not in the tree */
    Transform3D GltfLevelsOfDetail::frame_of(Node *p_node, Node *p_ancestor) {
        Transform3D frame;
        Node *node = p_node;
        while (node != nullptr && node != p_ancestor) {
            const Node3D *spatial = Object::cast_to<Node3D>(node);
            if (spatial != nullptr) {
                frame = spatial->get_transform() * frame;
            }
            node = node->get_parent();
        }
        return frame;
    }
} // namespace godot
