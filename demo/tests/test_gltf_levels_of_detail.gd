extends GutTest

## A glTF model's levels of detail (MSFT_lod) as the library reads them (GltfLevelsOfDetail): a
## node's lower level, of no scene, put under it where it stands, drawn from the node's distance on
## and the node's own meshes up to it - its extras' distance, else of its screen coverage - one level
## drawn at a time however its parts turn; the nodes of levels listed on the scene's root

const DIRECTORY:String = "user://gltf_levels_of_detail"
const MODEL:String = "lod.gltf"
const DISTANCE:float = 80.0
const HYSTERESIS:float = 5.0
## Where a hose's skeleton stands in its node's frame, and its vertices in the model
const HOSE_RIG_PLACE:Vector3 = Vector3(7.0, 0.7, -0.6)
const BOGIE_ORIGIN:Vector3 = Vector3(4.0, 0.5, 0.0)
## The bogie by its path from the scene's root, the model's root node under it
const BOGIE:String = "Model/Vehicle/Bogie"
## The triangles of a box's mesh, each level's
const BOX_TRIANGLES:int = 12
## A screen coverage a level gives way at, and the field of view a distance is taken of it for [deg]:
## the camera's default
const COVERAGE:float = 0.1
const COVERAGE_FOV:float = 75.0
## A node's extras as Godot's glTF reading keeps them, and the key of them turning it by a channel
const NODE_EXTRAS_META:StringName = &"extras"
const ROTATION_CONTROL_KEY:String = "rotation_control"
const ROTATION_AXIS_KEY:String = "axis"


func before_each() -> void:
    DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(DIRECTORY))


func after_each() -> void:
    var directory:String = ProjectSettings.globalize_path(DIRECTORY)
    for file:String in DirAccess.get_files_at(directory):
        DirAccess.remove_absolute(directory.path_join(file))
    DirAccess.remove_absolute(directory)


func _mesh(name:String) -> MeshInstance3D:
    var mesh:MeshInstance3D = MeshInstance3D.new()
    mesh.name = name
    mesh.mesh = BoxMesh.new()
    return mesh


## A vehicle of a glass and a bogie at its place, and the bogie's lower level written as a scene's
## root by Godot, taken out of the scene as MSFT_lod has it, of the bogie's extras `extras`
func _model(extras:Dictionary) -> String:
    var root:Node3D = Node3D.new()
    root.name = "Model"
    var vehicle:Node3D = Node3D.new()
    vehicle.name = "Vehicle"
    root.add_child(vehicle)
    var glass:MeshInstance3D = _mesh("Glass")
    var bogie:MeshInstance3D = _mesh("Bogie")
    bogie.position = BOGIE_ORIGIN
    var lower:MeshInstance3D = _mesh("Bogie_LOD1")
    lower.position = BOGIE_ORIGIN
    for node:Node in [glass, bogie]:
        vehicle.add_child(node)
    root.add_child(lower)
    for node:Node in [vehicle, glass, bogie, lower]:
        node.owner = root
    var document:GLTFDocument = GLTFDocument.new()
    var state:GLTFState = GLTFState.new()
    document.append_from_scene(root, state)
    var path:String = ProjectSettings.globalize_path(DIRECTORY).path_join(MODEL)
    document.write_to_filesystem(state, path)
    root.free()
    var gltf:Dictionary = JSON.parse_string(FileAccess.get_file_as_string(path))
    var indices:Dictionary = {}
    for index:int in gltf["nodes"].size():
        indices[gltf["nodes"][index].get("name", "")] = index
    # the JSON's indices are floats, which an erase of the int would not find
    var lower_index:int = indices["Bogie_LOD1"]
    gltf["scenes"][0]["nodes"] = gltf["scenes"][0]["nodes"].filter(func(child:float) -> bool: return not int(child) == lower_index)
    for node:Dictionary in gltf["nodes"]:
        if node.has("children"):
            node["children"] = node["children"].filter(func(child:float) -> bool: return not int(child) == lower_index)
    gltf["nodes"][indices["Bogie"]]["extensions"] = {"MSFT_lod": {"ids": [lower_index]}}
    gltf["nodes"][indices["Bogie"]]["extras"] = extras
    gltf["extensionsUsed"] = ["MSFT_lod"]
    FileAccess.open(path, FileAccess.WRITE).store_string(JSON.stringify(gltf))
    return path


## The scene of the model at `path`, as any reader of glTF makes it
func _scene(path:String) -> Node:
    var document:GLTFDocument = GLTFDocument.new()
    var state:GLTFState = GLTFState.new()
    assert_eq(document.append_from_file(path, state), OK)
    var root:Node = document.generate_scene(state)
    autofree(root)
    return root


func test_a_lower_level_is_put_under_its_node_drawn_from_its_distance() -> void:
    var root:Node = _scene(_model({"lod_distances_m": [DISTANCE], "lod_hysteresis_m": HYSTERESIS}))

    var bogie:MeshInstance3D = root.find_child("Bogie", true, false) as MeshInstance3D
    var lower:MeshInstance3D = root.find_child("Bogie_LOD1", true, false) as MeshInstance3D
    assert_not_null(lower, "made of no scene")
    if not (bogie and lower):
        return
    assert_eq(lower.get_parent(), bogie, "under the node it is a level of, posed with it")
    assert_eq(lower.position, Vector3.ZERO, "where the node stands")
    assert_eq(bogie.visibility_range_end, DISTANCE, "the node's own up to its distance")
    assert_eq(bogie.visibility_range_end_margin, 0.0, "switching right at it")
    assert_eq(lower.visibility_range_begin, DISTANCE, "the lower level from it on")
    assert_eq(lower.visibility_range_end, 0.0, "to any distance")
    assert_eq(lower.visibility_range_fade_mode, GeometryInstance3D.VISIBILITY_RANGE_FADE_DISABLED)
    assert_eq(bogie.custom_aabb.get_center(), Vector3.ZERO, "measured from the middle of the node's own meshes")
    assert_true(lower.custom_aabb.encloses(lower.get_aabb()), "its box holding its mesh")


func test_a_level_of_no_distance_is_drawn_from_its_screen_coverage() -> void:
    var root:Node = _scene(_model({"MSFT_screencoverage": [COVERAGE]}))

    var lower:MeshInstance3D = root.find_child("Bogie_LOD1", true, false) as MeshInstance3D
    # a box of 1 m covering the share of the screen at the camera's field of view
    var distance:float = 1.0 / (2.0 * COVERAGE * tan(deg_to_rad(COVERAGE_FOV) / 2.0))
    assert_almost_eq(lower.visibility_range_begin if lower else 0.0, distance, 0.01,
            "where a box of 1 m covers its share of the screen")


func test_the_nodes_of_levels_are_listed_on_the_root() -> void:
    var root:Node = _scene(_model({"lod_distances_m": [DISTANCE], "lod_hysteresis_m": HYSTERESIS}))

    var levels:Dictionary = GltfLevelsOfDetail.levels_get(root)
    assert_eq(levels.keys(), [BOGIE], "the bogie by its path")
    var bogie:Dictionary = levels.get(BOGIE, {})
    assert_eq(bogie.get("levels"), PackedStringArray(["Bogie_LOD1"]), "its lower level")
    assert_eq(bogie.get("distances"), PackedFloat64Array([DISTANCE]), "as the model gives it")
    assert_eq(bogie.get("hysteresis"), HYSTERESIS)
    assert_eq(bogie.get("center"), BOGIE_ORIGIN, "the middle of its own mesh")
    assert_eq(bogie.get("triangles"), PackedInt64Array([BOX_TRIANGLES, BOX_TRIANGLES]), "each level's, a box's")
    assert_eq(GltfLevelsOfDetail.levels_get(_scene(_plain())), {}, "none of a model of none")


## A model of no levels: a box alone
func _plain() -> String:
    var root:Node3D = Node3D.new()
    var box:MeshInstance3D = _mesh("Box")
    root.add_child(box)
    box.owner = root
    var document:GLTFDocument = GLTFDocument.new()
    var state:GLTFState = GLTFState.new()
    document.append_from_scene(root, state)
    var path:String = ProjectSettings.globalize_path(DIRECTORY).path_join("plain.gltf")
    document.write_to_filesystem(state, path)
    root.free()
    return path


## A node's parts drawn while its lower level is hidden for the camera being nearer than its distance
## (Godot's HLOD, visibility_parent): never neither nor both, however a part is turned
func test_a_nodes_parts_are_drawn_while_its_lower_level_is_hidden_near() -> void:
    var detailed:Node3D = Node3D.new()
    autofree(detailed)
    var axle:MeshInstance3D = _mesh("Axle")
    detailed.add_child(axle)
    var lower:MeshInstance3D = _mesh("Gear_LOD1")
    detailed.add_child(lower)
    var levels:PackedStringArray = ["Gear_LOD1"]
    GltfLevelsOfDetail.levels_set(detailed, levels, PackedFloat64Array([DISTANCE]), HYSTERESIS)

    assert_eq(axle.get_node_or_null(axle.visibility_parent), lower, "the part following its lower level")
    assert_eq(axle.visibility_range_end, 0.0, "of no distance of its own")
    assert_eq(lower.visibility_range_begin, DISTANCE, "the lower level measuring it")
    assert_eq(lower.visibility_parent, NodePath(), "the last level of no parent")


## A part of a lower level split as its node is (Axle_2_LOD1 of Axle_2) the one its own part follows:
## the two measured from one point, as they turn alike; a part of none the level's still mesh
func test_a_part_follows_its_own_part_of_the_lower_level() -> void:
    var detailed:Node3D = Node3D.new()
    detailed.name = "Gear"
    autofree(detailed)
    for name:String in ["Axle_1", "Axle_2", "Frame"]:
        detailed.add_child(_mesh(name))
    var lower:Node3D = Node3D.new()
    lower.name = "Gear_LOD1"
    detailed.add_child(lower)
    for name:String in ["Axle_1_LOD1", "Axle_2_LOD1", "Frame_Low"]:
        lower.add_child(_mesh(name))
    for name:String in ["Axle_1_LOD1", "Axle_2_LOD1"]:
        lower.get_node(name).set_meta(NODE_EXTRAS_META,
                {ROTATION_CONTROL_KEY: {ROTATION_AXIS_KEY: [0.0, 1.0, 0.0]}})
    var levels:PackedStringArray = ["Gear_LOD1"]
    GltfLevelsOfDetail.levels_set(detailed, levels, PackedFloat64Array([DISTANCE]), HYSTERESIS)

    var axle:MeshInstance3D = detailed.get_node("Axle_2")
    assert_eq(axle.get_node_or_null(axle.visibility_parent), lower.get_node("Axle_2_LOD1"), "its own part")
    var frame:MeshInstance3D = detailed.get_node("Frame")
    assert_eq(frame.get_node_or_null(frame.visibility_parent), lower.get_node("Frame_Low"),
            "of none, the lower level's mesh none turns")


## A mesh a channel turns (rotation_control) measured from a point of its turn that stays where it
## is: its level's distance from the camera the same however it is turned, where the middle of the
## node's meshes went round with it and flickered its level across the distance it gives way at
func test_a_turning_meshs_level_is_measured_from_a_point_its_turn_keeps() -> void:
    var detailed:Node3D = Node3D.new()
    autofree(detailed)
    detailed.add_child(_mesh("Frame"))
    var axle:Node3D = Node3D.new()
    axle.name = "Axle"
    axle.position = Vector3(1.0, 0.0, 0.0)
    axle.set_meta(NODE_EXTRAS_META, {ROTATION_CONTROL_KEY: {
            "source": "axle.0.angle", ROTATION_AXIS_KEY: [0.0, 0.0, -1.0]}})
    detailed.add_child(axle)
    var wheel:MeshInstance3D = _mesh("Wheel")
    axle.add_child(wheel)
    var levels:PackedStringArray = []
    GltfLevelsOfDetail.levels_set(detailed, levels, PackedFloat64Array([DISTANCE]), HYSTERESIS)

    var at_rest:Vector3 = axle.transform * wheel.custom_aabb.get_center()
    axle.rotate_object_local(Vector3(0.0, 0.0, -1.0), PI / 2.0)
    assert_true((axle.transform * wheel.custom_aabb.get_center()).is_equal_approx(at_rest), "where it was, turned")
    assert_true(wheel.custom_aabb.encloses(wheel.get_aabb()), "its box holding its mesh")


## A skinned mesh - a brake hose of a skeleton placed away from the root - boxed where its bones draw
## it: its vertices in the scene root's frame, not moved by the nodes above it, so it is never culled
## for a box beside it (seen from above, the hose vanished at a turn of the camera)
func test_a_skinned_mesh_is_boxed_where_its_bones_draw_it() -> void:
    var root:Node3D = Node3D.new()
    autofree(root)
    var detailed:Node3D = Node3D.new()
    detailed.name = "Exterior"
    root.add_child(detailed)
    var rig:Skeleton3D = Skeleton3D.new()
    rig.position = HOSE_RIG_PLACE
    detailed.add_child(rig)
    var hose:MeshInstance3D = MeshInstance3D.new()
    hose.name = "Hose"
    var box:BoxMesh = BoxMesh.new()
    box.size = Vector3.ONE * 0.2
    # its vertices where it hangs in the model, as glTF gives a skinned mesh's
    var placed:ArrayMesh = ArrayMesh.new()
    var arrays:Array = box.get_mesh_arrays()
    var vertices:PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
    for index:int in vertices.size():
        vertices[index] += HOSE_RIG_PLACE
    arrays[Mesh.ARRAY_VERTEX] = vertices
    placed.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
    hose.mesh = placed
    hose.skin = Skin.new()
    rig.add_child(hose)
    var lower:MeshInstance3D = _mesh("Exterior_LOD1")
    detailed.add_child(lower)

    GltfLevelsOfDetail.levels_set(detailed, PackedStringArray(["Exterior_LOD1"]), PackedFloat64Array([DISTANCE]), HYSTERESIS)

    # its box in its own frame, where the bones draw it: around the rig's origin, not past it
    var drawn:AABB = hose.global_transform * hose.custom_aabb if hose.is_inside_tree() \
            else (rig.transform * hose.transform) * hose.custom_aabb
    assert_true(drawn.has_point(HOSE_RIG_PLACE), "holding the hose where it hangs")

