extends ReloadedGutTest

## SceneModelRenderingBackend: a Godot scene as a model of ModelRenderingServer's, by the backend's
## name - its nodes the parts, posed, hidden and picked as the scene's meshes stand

const BACKEND:StringName = &"scene"
const MODEL:String = "res://tests/fixtures/scene_model.tscn"
## The fixture's Wheel, and its hull's half length along Z
const WHEEL_ORIGIN:Vector3 = Vector3(1.0, 0.0, 1.0)
const HULL_HALF_LENGTH:float = 2.0
const RAY_LENGTH:float = 10.0
const POSE_SHIFT:Vector3 = Vector3(0.0, 0.0, 5.0)
## How far from the camera a placement of the test is built [m], where the camera goes to leave it -
## a few of the streaming's chunks away -, and how long the streaming may take
const PLACEMENT_RANGE:float = 50.0
const CAMERA_AWAY:Vector3 = Vector3(4000.0, 0.0, 0.0)
const STREAM_TIMEOUT_SEC:float = 5.0
## Between a URI's scheme - the backend's name - and its path (ReloadedUri)
const URI_SEPARATOR:String = "://"

var _instance:RID = RID()


func after_each() -> void:
    if _instance.is_valid():
        ModelRenderingServer.instance_free(_instance)
    _instance = RID()


func _create(instancer:ModelRenderingServer.Instancer,
        kind:ModelRenderingServer.InstanceKind = ModelRenderingServer.INSTANCE_KIND_DYNAMIC) -> RID:
    var model:Resource = ModelRenderingServer.model_load(BACKEND, MODEL)
    _instance = ModelRenderingServer.instance_create(BACKEND, model, instancer, kind)
    return _instance


## The GI modes of the meshes an instance of [param kind] is built of, as nodes
func _built_gi_modes(kind:ModelRenderingServer.InstanceKind) -> Array[GeometryInstance3D.GIMode]:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var instance:RID = _create(ModelRenderingServer.INSTANCER_NODES, kind)
    ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(instance)
    var modes:Array[GeometryInstance3D.GIMode] = []
    for mesh:Node in attached.find_children("*", "MeshInstance3D", true, false):
        modes.append((mesh as MeshInstance3D).gi_mode)
    return modes


func test_a_model_is_found_by_the_uri_of_its_backend() -> void:
    var uri:String = BACKEND + URI_SEPARATOR + MODEL
    assert_eq(ReloadedUri.scheme(uri), String(BACKEND), "the backend is the URI's scheme")
    assert_eq(ModelRenderingServer.model_load_uri(uri), ModelRenderingServer.model_load(BACKEND, MODEL),
            "the backend's model of the URI's path, the one instance of it")
    _instance = ModelRenderingServer.instance_register_uri(uri, PackedStringArray(), Transform3D(), 0.0,
            PLACEMENT_RANGE, RID())
    assert_true(_instance.is_valid(), "a placement registered by the URI")


func test_a_model_of_no_backend_by_its_uri_is_none() -> void:
    assert_null(ModelRenderingServer.model_load_uri("unknown" + URI_SEPARATOR + MODEL),
            "a scheme no backend is registered as has no model")
    assert_push_warning("unknown", "warned of, naming the URI")
    assert_false(ModelRenderingServer.instance_register_uri(MODEL, PackedStringArray(), Transform3D(), 0.0,
            PLACEMENT_RANGE, RID()).is_valid(), "a name of no scheme registers nothing")
    assert_push_warning(MODEL, "warned of, naming the URI")


## The segment from in front of the hull along -Z, through its middle
func _hit_hull() -> Dictionary:
    return ModelRenderingServer.instance_intersect_segment(_instance,
            Vector3(0.0, 0.0, RAY_LENGTH), Vector3(0.0, 0.0, -RAY_LENGTH))


func test_a_scenes_nodes_are_its_parts() -> void:
    var instance:RID = _create(ModelRenderingServer.INSTANCER_OPTIMIZED)

    assert_true(ModelRenderingServer.instance_has_part(instance, "Wheel"))
    assert_false(ModelRenderingServer.instance_has_part(instance, "Bogie"))
    assert_eq(ModelRenderingServer.instance_get_part_transform(instance, "Wheel").origin, WHEEL_ORIGIN)
    assert_eq(ModelRenderingServer.instance_has_light(instance, "headlight"), false, "a scene has no lights")
    assert_almost_eq(ModelRenderingServer.instance_get_aabb(instance).end.z, HULL_HALF_LENGTH, 0.001)


func test_its_meshes_are_picked_as_they_stand_posed() -> void:
    var instance:RID = _create(ModelRenderingServer.INSTANCER_OPTIMIZED)
    watch_signals(ModelRenderingServer)
    ModelRenderingServer.instance_build(instance)
    assert_signal_emitted_with_parameters(ModelRenderingServer, "instance_built", [instance])

    assert_almost_eq(float(_hit_hull()["distance"]), RAY_LENGTH - HULL_HALF_LENGTH, 0.001, "the hull's front")
    var poses:Dictionary = {"Body": Transform3D(Basis(), POSE_SHIFT)}
    ModelRenderingServer.instance_set_part_poses(instance, poses)
    assert_almost_eq(float(_hit_hull()["distance"]), RAY_LENGTH - HULL_HALF_LENGTH - POSE_SHIFT.z, 0.001,
            "the body posed forward")
    ModelRenderingServer.instance_set_part_visible(instance, "Body", false)
    assert_eq(_hit_hull(), {}, "a hidden part is not picked")


func test_built_as_nodes_it_is_the_scene_under_the_attached_node() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var instance:RID = _create(ModelRenderingServer.INSTANCER_NODES)
    ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())

    ModelRenderingServer.instance_build(instance)
    ModelRenderingServer.instance_set_part_visible(instance, "Wheel", false)

    var wheel:Node3D = attached.find_child("Wheel", true, false) as Node3D
    assert_not_null(wheel, "the scene's nodes under the attached node")
    assert_false(wheel.visible, "a hidden part's node hidden")


## A dynamic instance moves: baked into SDFGI's distance field where a cascade found it, it would
## shade itself black after it has moved on - it takes the GI without making it; the scenery's
## stays baked
func test_a_dynamic_instance_is_not_baked_into_the_gi() -> void:
    var dynamic:Array[GeometryInstance3D.GIMode] = _built_gi_modes(ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    assert_gt(dynamic.size(), 0, "the scene has meshes")
    for mode:GeometryInstance3D.GIMode in dynamic:
        assert_eq(mode, GeometryInstance3D.GI_MODE_DYNAMIC, "a dynamic instance's mesh")

    ModelRenderingServer.instance_free(_instance)
    var static_modes:Array[GeometryInstance3D.GIMode] = _built_gi_modes(ModelRenderingServer.INSTANCE_KIND_STATIC)
    for mode:GeometryInstance3D.GIMode in static_modes:
        assert_eq(mode, GeometryInstance3D.GI_MODE_STATIC, "a static instance's mesh")


## The render layers a model is drawn on, set through the server: the scene's meshes on them; and
## the smoke of a model of no emitters, set the same way, nothing
const INTERIOR_LAYER:int = 1 << 4


func test_its_meshes_are_drawn_on_the_layers_set() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var instance:RID = _create(ModelRenderingServer.INSTANCER_NODES)
    ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(instance)

    ModelRenderingServer.instance_set_layer_mask(instance, INTERIOR_LAYER)
    ModelRenderingServer.instance_set_smoke_intensity(instance, 1.0)

    var meshes:Array[Node] = attached.find_children("*", "MeshInstance3D", true, false)
    assert_true(meshes.size() > 0)
    for mesh:Node in meshes:
        assert_eq((mesh as MeshInstance3D).layers, INTERIOR_LAYER, mesh.name)


## A model of two bogies of an axle each, both axles of the same name, saved where the backend loads it of
const BOGIES_MODEL:String = "user://scene_model_bogies.scn"
const AXLE_SHIFT:Vector3 = Vector3(0.0, 0.0, 1.0)


func test_a_part_is_a_node_by_its_path_or_by_a_name_no_other_has() -> void:
    var root:Node3D = Node3D.new()
    for bogie_name:String in ["Bogie_A", "Bogie_B"]:
        var bogie:Node3D = Node3D.new()
        bogie.name = bogie_name
        root.add_child(bogie)
        bogie.owner = root
        var axle:MeshInstance3D = MeshInstance3D.new()
        axle.name = "Axle"
        axle.mesh = BoxMesh.new()
        bogie.add_child(axle)
        axle.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, BOGIES_MODEL), OK)
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, BOGIES_MODEL),
            ModelRenderingServer.INSTANCER_NODES, ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)

    assert_true(ModelRenderingServer.instance_has_part(_instance, "Bogie_B/Axle"), "by its path")
    assert_true(ModelRenderingServer.instance_has_part(_instance, "Bogie_A"), "by a name no other node has")
    assert_false(ModelRenderingServer.instance_has_part(_instance, "Axle"), "a name of two nodes names neither")
    ModelRenderingServer.instance_set_part_poses(_instance, {"Bogie_B/Axle": Transform3D(Basis(), AXLE_SHIFT)})
    var drawn_root:Node = attached.get_child(0)
    assert_eq((drawn_root.get_node("Bogie_B/Axle") as Node3D).position, AXLE_SHIFT, "the one of the path posed")
    assert_eq((drawn_root.get_node("Bogie_A/Axle") as Node3D).position, Vector3.ZERO, "the other left")


## A model of one mesh of an emissive surface and a plain one, saved where the backend loads it of
const EMISSIVE_MODEL:String = "user://scene_model_emissive.scn"
const EMISSION_ENERGY:float = 2.0


func test_lit_only_the_emissive_surfaces_of_a_mesh_are_drawn_lit() -> void:
    var lamp:StandardMaterial3D = StandardMaterial3D.new()
    lamp.emission_enabled = true
    var wall:StandardMaterial3D = StandardMaterial3D.new()
    var mesh:ArrayMesh = ArrayMesh.new()
    for material:StandardMaterial3D in [lamp, wall]:
        mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, BoxMesh.new().get_mesh_arrays())
        mesh.surface_set_material(mesh.get_surface_count() - 1, material)
    var root:Node3D = Node3D.new()
    var interior:MeshInstance3D = MeshInstance3D.new()
    interior.name = "Interior"
    interior.mesh = mesh
    root.add_child(interior)
    interior.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, EMISSIVE_MODEL), OK)
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, EMISSIVE_MODEL),
            ModelRenderingServer.INSTANCER_NODES, ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)

    ModelRenderingServer.instance_set_emission_energy(_instance, EMISSION_ENERGY)

    var drawn:MeshInstance3D = attached.find_child("Interior", true, false) as MeshInstance3D
    var lit:StandardMaterial3D = drawn.get_surface_override_material(0) as StandardMaterial3D
    assert_not_null(lit, "the emissive surface lit")
    assert_eq(lit.emission_energy_multiplier, EMISSION_ENERGY)
    assert_null(drawn.get_surface_override_material(1), "the plain one of its own material")


## instance_find_nearest_hit(): of the built, visible instances on a segment, the nearest - what
## hides a pickable behind it (SceneryHUDMouseServer)
func test_the_nearest_built_instance_on_a_segment_is_found() -> void:
    var model:Resource = ModelRenderingServer.model_load(BACKEND, MODEL)
    var near:RID = ModelRenderingServer.instance_create(BACKEND, model, ModelRenderingServer.INSTANCER_OPTIMIZED,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    var far:RID = _create(ModelRenderingServer.INSTANCER_OPTIMIZED)
    ModelRenderingServer.instance_set_transform(near, Transform3D(Basis(), POSE_SHIFT))
    var from:Vector3 = Vector3(0.0, 0.0, RAY_LENGTH)
    var to:Vector3 = Vector3(0.0, 0.0, -RAY_LENGTH)

    assert_eq(ModelRenderingServer.instance_find_nearest_hit(from, to), {}, "nothing built yet")
    ModelRenderingServer.instance_build(near)
    ModelRenderingServer.instance_build(far)
    var hit:Dictionary = ModelRenderingServer.instance_find_nearest_hit(from, to)
    assert_eq(hit.get("instance"), near, "the one in front")
    assert_almost_eq(float(hit.get("distance", 0.0)), RAY_LENGTH - HULL_HALF_LENGTH - POSE_SHIFT.z, 0.001)
    ModelRenderingServer.instance_set_visible(near, false)
    assert_eq(ModelRenderingServer.instance_find_nearest_hit(from, to).get("instance"), far, "a hidden one hides nothing")
    ModelRenderingServer.instance_free(near)


## A placement the camera leaves is cleared by its backend: the server hears instance_cleared and
## no longer searches it - a backend's instance_get_aabb() of an instance whose model it released
## crashed the hit search (libreloaded#69)
func test_a_placement_the_camera_has_left_is_not_searched() -> void:
    var camera:Camera3D = add_child_autoqfree(Camera3D.new())
    SceneryStreamingServer.streaming_set_camera(camera.get_instance_id())
    var built:Array[RID] = []
    var cleared:Array[RID] = []
    var on_built:Callable = func(instance:RID) -> void: built.append(instance)
    var on_cleared:Callable = func(instance:RID) -> void: cleared.append(instance)
    ModelRenderingServer.instance_built.connect(on_built)
    ModelRenderingServer.instance_cleared.connect(on_cleared)
    _instance = ModelRenderingServer.instance_register(BACKEND, MODEL, PackedStringArray(), Transform3D(), 0.0,
            PLACEMENT_RANGE, camera.get_world_3d().scenario)
    var from:Vector3 = Vector3(0.0, 0.0, RAY_LENGTH)
    var to:Vector3 = Vector3(0.0, 0.0, -RAY_LENGTH)

    await wait_until(func() -> bool: return built.has(_instance), STREAM_TIMEOUT_SEC)
    assert_eq(ModelRenderingServer.instance_find_nearest_hit(from, to).get("instance"), _instance, "built near the camera")
    camera.position = CAMERA_AWAY
    await wait_until(func() -> bool: return cleared.has(_instance), STREAM_TIMEOUT_SEC)
    assert_eq(cleared, [_instance] as Array[RID], "cleared once the camera has left")
    assert_eq(ModelRenderingServer.instance_find_nearest_hit(from, to), {}, "not searched since")
    ModelRenderingServer.instance_built.disconnect(on_built)
    ModelRenderingServer.instance_cleared.disconnect(on_cleared)
    SceneryStreamingServer.streaming_set_camera(0)


## A model of a hull's collision box (vehicle.collision.body) and a door's (vehicle.collision.interior)
const COLLISION_MODEL:String = "res://tests/fixtures/scene_model_collision.tscn"
## The fixture's Door, its box's half depth along X; how far a pose of the door moves it
const DOOR_ORIGIN:Vector3 = Vector3(3.0, 0.0, 0.0)
const DOOR_HALF_DEPTH:float = 0.05
const DOOR_SHIFT:Vector3 = Vector3(0.0, 0.0, 2.0)
const HULL_HALF_WIDTH:float = 1.0
## A point of the hull a ray along X through misses the door
const BESIDE_DOOR:Vector3 = Vector3(0.0, 0.0, -1.5)
## The layers of the roles' shapes (ModelRenderingServer)
const BODY_LAYER_SETTING:String = "reloaded/physics/vehicle_body_layer"
const INTERIOR_LAYER_SETTING:String = "reloaded/physics/vehicle_interior_layer"
## How long a kinematic body may take to stand where it is put
const PHYSICS_TIMEOUT_SEC:float = 1.0


func _collision_instance(space:RID) -> RID:
    var model:Resource = ModelRenderingServer.model_load(BACKEND, COLLISION_MODEL)
    _instance = ModelRenderingServer.instance_create(BACKEND, model, ModelRenderingServer.INSTANCER_OPTIMIZED,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_set_space(_instance, space)
    ModelRenderingServer.instance_build(_instance)
    return _instance


## What a ray of the layers of `mask` from +X along -X through `at` hits first in `space`
func _ray_hit(space:RID, at:Vector3, mask:int) -> Dictionary:
    var query:PhysicsRayQueryParameters3D = PhysicsRayQueryParameters3D.create(
            at + Vector3.RIGHT * RAY_LENGTH, at - Vector3.RIGHT * RAY_LENGTH, mask)
    return PhysicsServer3D.space_get_direct_state(space).intersect_ray(query)


func _space() -> RID:
    var node:Node3D = add_child_autofree(Node3D.new())
    return node.get_world_3d().space


func test_a_models_collision_shapes_stand_in_the_space_on_their_roles_layers() -> void:
    var space:RID = _space()
    _collision_instance(space)
    await wait_physics_frames(2)
    var body_layer:int = ProjectSettings.get_setting(BODY_LAYER_SETTING)
    var interior_layer:int = ProjectSettings.get_setting(INTERIOR_LAYER_SETTING)

    var door:Dictionary = _ray_hit(space, DOOR_ORIGIN, interior_layer)
    assert_almost_eq(Vector3(door.get("position", Vector3.INF)).x, DOOR_ORIGIN.x + DOOR_HALF_DEPTH, 0.001,
            "the door's box where the door stands, on the interior's layer")
    var hull:Dictionary = _ray_hit(space, BESIDE_DOOR, body_layer)
    assert_almost_eq(Vector3(hull.get("position", Vector3.INF)).x, HULL_HALF_WIDTH, 0.001, "the hull's on the body's")
    assert_eq(_ray_hit(space, BESIDE_DOOR, interior_layer), {}, "the hull on no other layer")


func test_a_collision_shape_moves_with_its_parts_pose() -> void:
    var space:RID = _space()
    var instance:RID = _collision_instance(space)
    var interior_layer:int = ProjectSettings.get_setting(INTERIOR_LAYER_SETTING)
    await wait_physics_frames(2)
    ModelRenderingServer.instance_set_part_poses(instance, {"Door": Transform3D(Basis(), DOOR_SHIFT)})
    # a kinematic body moves where it is put by the steps of the physics
    await wait_until(func() -> bool: return _ray_hit(space, DOOR_ORIGIN, interior_layer).is_empty(),
            PHYSICS_TIMEOUT_SEC)

    assert_eq(_ray_hit(space, DOOR_ORIGIN, interior_layer), {}, "gone from where the door stood")
    assert_false(_ray_hit(space, DOOR_ORIGIN + DOOR_SHIFT, interior_layer).is_empty(), "where the pose puts it")


func test_a_model_in_no_space_collides_with_nothing() -> void:
    var space:RID = _space()
    var instance:RID = _collision_instance(RID())
    await wait_physics_frames(2)
    var body_layer:int = ProjectSettings.get_setting(BODY_LAYER_SETTING)
    assert_eq(_ray_hit(space, Vector3.ZERO, body_layer), {}, "no space set")

    ModelRenderingServer.instance_set_space(instance, space)
    await wait_physics_frames(2)
    assert_false(_ray_hit(space, Vector3.ZERO, body_layer).is_empty(), "in the space once set")


## A model's nodes turned by channels (the model format's rotation_control): a crank by an axle's
## angle, the coupling rod on its pin turned back by the same angle, so it keeps level as its pin
## goes round; a lever of no channel's value at its default, within its limits
const RODS_MODEL:String = "res://tests/fixtures/scene_model_rods.tscn"
const CRANK_ORIGIN:Vector3 = Vector3(0.0, 0.5, 0.0)
const CRANK_PIN:Vector3 = Vector3(0.0, 0.0, 0.25)
const AXLE_CHANNEL:String = "axle.1.angle"
const LEVER_LIMIT:float = 0.25
const ROD_HALF_LENGTH:float = 1.0
const QUARTER_TURNS:int = 4


func _rods_instance(instancer:ModelRenderingServer.Instancer) -> RID:
    var model:Resource = ModelRenderingServer.model_load(BACKEND, RODS_MODEL)
    _instance = ModelRenderingServer.instance_create(BACKEND, model, instancer,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    return _instance


func test_a_coupling_rod_keeps_level_on_its_crank_pin() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var instance:RID = _rods_instance(ModelRenderingServer.INSTANCER_NODES)
    ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(instance)
    var rod:Node3D = attached.find_child("Rod", true, false) as Node3D

    for quarter:int in QUARTER_TURNS:
        var angle:float = quarter * PI / 2.0
        ModelRenderingServer.instance_set_channels(instance, {AXLE_CHANNEL: angle})
        var pin:Vector3 = CRANK_ORIGIN + Basis(Vector3.RIGHT, angle) * CRANK_PIN
        assert_true(rod.global_transform.origin.is_equal_approx(pin), "the rod on the pin at %d deg" % (quarter * 90))
        assert_true(rod.global_transform.basis.is_equal_approx(Basis()), "the rod level at %d deg" % (quarter * 90))


func test_a_part_of_no_channels_value_stands_at_its_default_within_its_limits() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var instance:RID = _rods_instance(ModelRenderingServer.INSTANCER_NODES)
    ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(instance)

    var lever:Node3D = attached.find_child("Lever", true, false) as Node3D
    assert_true(lever.transform.basis.is_equal_approx(Basis(Vector3.UP, LEVER_LIMIT)), "the default clamped to the limit")


func test_channels_set_before_the_build_pose_the_meshes_drawn_optimized() -> void:
    var instance:RID = _rods_instance(ModelRenderingServer.INSTANCER_OPTIMIZED)
    ModelRenderingServer.instance_set_channels(instance, {AXLE_CHANNEL: PI})
    ModelRenderingServer.instance_build(instance)

    # the rod half a turn round: its pin under the crank, the rod still along Z
    var pin:Vector3 = CRANK_ORIGIN + Basis(Vector3.RIGHT, PI) * CRANK_PIN
    var hit:Dictionary = ModelRenderingServer.instance_intersect_segment(
            instance, pin + Vector3(0.0, 0.0, 2.0 * ROD_HALF_LENGTH), pin - Vector3(0.0, 0.0, 2.0 * ROD_HALF_LENGTH))
    assert_almost_eq(float(hit.get("distance", -1.0)), ROD_HALF_LENGTH, 0.001, "the rod's end where the pin took it")


func test_a_part_driven_by_its_data_turns_by_its_channel_alone() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var instance:RID = _rods_instance(ModelRenderingServer.INSTANCER_NODES)
    ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(instance)
    var crank:Node3D = attached.find_child("Crank", true, false) as Node3D

    # the crank posed as a wheel too, by the same angle: turned once, as the rod on it
    ModelRenderingServer.instance_set_part_poses(instance, {"Crank": Transform3D(Basis(Vector3.RIGHT, PI / 2.0))})
    ModelRenderingServer.instance_set_channels(instance, {AXLE_CHANNEL: PI / 2.0})
    assert_true(crank.transform.basis.is_equal_approx(Basis(Vector3.RIGHT, PI / 2.0)), "a quarter turn, not a half")



## A door shifted by its channel (the model format's translation_control): along its axis by the value
## times the scale [m], within its limits, on top of where it stands
const DOOR_CHANNEL:String = "door.position"
const DOOR_REST:Vector3 = Vector3(1.0, 0.0, 0.0)
const DOOR_HALF_OPEN:float = 0.4
const DOOR_LIMIT:float = 0.6


func test_a_door_slides_along_its_axis_by_its_channel_within_its_limits() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var instance:RID = _rods_instance(ModelRenderingServer.INSTANCER_NODES)
    ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(instance)
    var door:Node3D = attached.find_child("Door", true, false) as Node3D

    ModelRenderingServer.instance_set_channels(instance, {DOOR_CHANNEL: 0.5})
    assert_true(door.transform.origin.is_equal_approx(DOOR_REST + Vector3(0.0, 0.0, DOOR_HALF_OPEN)), "half open")
    assert_true(door.transform.basis.is_equal_approx(Basis()), "not turned")
    ModelRenderingServer.instance_set_channels(instance, {DOOR_CHANNEL: 1.0})
    assert_true(door.transform.origin.is_equal_approx(DOOR_REST + Vector3(0.0, 0.0, DOOR_LIMIT)), "stopped at its limit")


func test_the_parts_moved_by_channels_are_given_with_their_channels() -> void:
    var instance:RID = _rods_instance(ModelRenderingServer.INSTANCER_OPTIMIZED)
    ModelRenderingServer.instance_build(instance)

    var sources:Array = ModelRenderingServer.instance_get_part_controls(instance).map(
            func(control:Dictionary) -> String: return String(control["source"]))
    assert_true(DOOR_CHANNEL in sources, "the door shifted")
    assert_true(AXLE_CHANNEL in sources, "the crank turned")

## A model's headlight dimmed by its channel (the model format's light_control): off of no value, at
## its own energy times the level, and its lens (light_id) lit at the same level
const LIGHTS_MODEL:String = "res://tests/fixtures/scene_model_lights.tscn"
const HEADLIGHT_CHANNEL:String = "headlight.front.left.level"
const HEADLIGHT_ENERGY:float = 8.0
const LENS_EMISSION:float = 4.0
const DIMMED:float = 0.5
const INTERIOR_CHANNEL:String = "interior.level"


func test_a_headlight_and_its_lens_shine_at_the_level_of_their_channel() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var model:Resource = ModelRenderingServer.model_load(BACKEND, LIGHTS_MODEL)
    _instance = ModelRenderingServer.instance_create(BACKEND, model, ModelRenderingServer.INSTANCER_NODES,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)
    var light:SpotLight3D = attached.find_child("Headlight", true, false) as SpotLight3D
    var lens:MeshInstance3D = attached.find_child("Lens", true, false) as MeshInstance3D
    var lens_emission:Callable = func() -> float:
        var drawn:BaseMaterial3D = lens.get_surface_override_material(0) as BaseMaterial3D
        return drawn.emission_energy_multiplier if drawn else -1.0

    assert_false(light.visible, "off of no value: its default")
    assert_almost_eq(lens_emission.call(), 0.0, 0.001, "the lens dark")

    ModelRenderingServer.instance_set_channels(_instance, {HEADLIGHT_CHANNEL: DIMMED})
    assert_true(light.visible)
    assert_almost_eq(light.light_energy, HEADLIGHT_ENERGY * DIMMED, 0.001, "its energy times the level")
    assert_almost_eq(lens_emission.call(), LENS_EMISSION * DIMMED, 0.001, "the lens at the same level")

    ModelRenderingServer.instance_set_channels(_instance, {HEADLIGHT_CHANNEL: 0.0})
    assert_false(light.visible, "off at 0")


## A part glowing of a channel of its own (its light_control beside its light_id), of no light of the
## model: lit at its channel's level as a light's lens is, dark of no value
func test_a_part_of_a_channel_of_its_own_glows_at_its_level() -> void:
    var root:Node3D = Node3D.new()
    root.name = "Coach"
    var glass:MeshInstance3D = MeshInstance3D.new()
    glass.name = "Glass"
    glass.mesh = BoxMesh.new()
    var material:StandardMaterial3D = StandardMaterial3D.new()
    material.emission_enabled = true
    material.emission_energy_multiplier = LENS_EMISSION
    glass.mesh.surface_set_material(0, material)
    glass.set_meta(&"extras", {"light_id": "vehicle.interior_light",
            "light_control": {"source": INTERIOR_CHANNEL, "default": 0.0}})
    root.add_child(glass)
    glass.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, scene, ModelRenderingServer.INSTANCER_NODES,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)
    var drawn:MeshInstance3D = attached.find_child("Glass", true, false) as MeshInstance3D
    var emission:Callable = func() -> float:
        var lit:BaseMaterial3D = drawn.get_surface_override_material(0) as BaseMaterial3D
        return lit.emission_energy_multiplier if lit else -1.0

    assert_almost_eq(emission.call(), 0.0, 0.001, "dark of no value: its default")
    ModelRenderingServer.instance_set_channels(_instance, {INTERIOR_CHANNEL: DIMMED})
    assert_almost_eq(emission.call(), LENS_EMISSION * DIMMED, 0.001, "at its channel's level")
    ModelRenderingServer.instance_set_channels(_instance, {INTERIOR_CHANNEL: 0.0})
    assert_almost_eq(emission.call(), 0.0, 0.001, "dark at 0")


## A node of the format's smoke_source an emitter of the SmokeServer while the instance is built, of
## the particles it describes; none once the instance is freed
func test_an_emitter_of_the_model_is_built_with_it() -> void:
    var root:Node3D = Node3D.new()
    root.name = "Engine"
    var exhaust:Node3D = Node3D.new()
    exhaust.name = "Exhaust_0"
    exhaust.position = Vector3(0.0, 3.0, 0.0)
    exhaust.set_meta(&"extras", {"smoke_source": {"rate": 40.0, "max_particles": 600, "lifetime": [3.0, 7.0],
            "speed": [1.5, 3.0], "size": [0.15, 0.3], "cone_angle": 0.12, "growth": 0.5,
            "acceleration": [0.0, 0.3, 0.0], "drag": 0.2, "inherit_velocity": 1.0,
            "material": "effects.diesel_smoke", "source": "engine.exhaust.0.output", "default": 0.0}})
    root.add_child(exhaust)
    exhaust.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    var before:int = int(SmokeServer.smoke_get_statistics()["total"])

    _instance = ModelRenderingServer.instance_create(BACKEND, scene, ModelRenderingServer.INSTANCER_OPTIMIZED,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_build(_instance)
    ModelRenderingServer.instance_set_channels(_instance, {"engine.exhaust.0.output": 0.5})

    assert_eq(int(SmokeServer.smoke_get_statistics()["total"]), before + 1, "an emitter of the node")
    ModelRenderingServer.instance_free(_instance)
    _instance = RID()
    assert_eq(int(SmokeServer.smoke_get_statistics()["total"]), before, "gone with the instance")


## A part of the model it governs not the visibility of - none hidden, no lens of a state - left as
## whoever else shows it leaves it as the lights' levels change (a cab's controls showing their lamps)
func test_a_part_it_governs_not_is_left_as_it_is_shown() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var model:Resource = ModelRenderingServer.model_load(BACKEND, LIGHTS_MODEL)
    _instance = ModelRenderingServer.instance_create(BACKEND, model, ModelRenderingServer.INSTANCER_NODES,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)
    var lens:Node3D = attached.find_child("Lens", true, false) as Node3D
    lens.visible = false

    ModelRenderingServer.instance_set_channels(_instance, {HEADLIGHT_CHANNEL: DIMMED})
    ModelRenderingServer.instance_set_channels(_instance, {HEADLIGHT_CHANNEL: 0.0})
    ModelRenderingServer.instance_set_channels(_instance, {HEADLIGHT_CHANNEL: DIMMED})

    assert_false(lens.visible, "hidden as it was hidden")
    assert_true((attached.find_child("Headlight", true, false) as Light3D).visible, "a light lit again")


## A model changed - its scene packed anew and announced (Resource.changed) - is built of as it is
## now: its light of the energy it has now, at its channel's level
func test_a_model_changed_is_built_of_as_it_is_now() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var scene:PackedScene = PackedScene.new()
    var made:Node = (ModelRenderingServer.model_load(BACKEND, LIGHTS_MODEL) as PackedScene).instantiate()
    scene.pack(made)
    made.free()
    _instance = ModelRenderingServer.instance_create(BACKEND, scene, ModelRenderingServer.INSTANCER_NODES,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)
    ModelRenderingServer.instance_set_channels(_instance, {HEADLIGHT_CHANNEL: DIMMED})
    var changed:Node = scene.instantiate()
    (changed.find_child("Headlight", true, false) as Light3D).light_energy = HEADLIGHT_ENERGY * 2.0
    scene.pack(changed)
    changed.free()
    scene.emit_changed()

    ModelRenderingServer.instance_build(_instance)
    # the nodes built before let go of at the frame's end
    await get_tree().process_frame

    var light:SpotLight3D = attached.find_child("Headlight", true, false) as SpotLight3D
    assert_almost_eq(light.light_energy, HEADLIGHT_ENERGY * 2.0 * DIMMED, 0.001, "its energy now times its level")


## A lens of a state of its light (the model format's light_state) drawn only in that state: the lit
## lamp's mesh while its light shines, the unlit one's while it does not; one of no state always
func test_a_lens_of_a_state_of_its_light_is_drawn_only_in_that_state() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var model:Resource = ModelRenderingServer.model_load(BACKEND, LIGHTS_MODEL)
    _instance = ModelRenderingServer.instance_create(BACKEND, model, ModelRenderingServer.INSTANCER_NODES,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)
    var lit:Node3D = attached.find_child("LensLit", true, false) as Node3D
    var unlit:Node3D = attached.find_child("LensUnlit", true, false) as Node3D
    var lens:Node3D = attached.find_child("Lens", true, false) as Node3D

    assert_false(lit.visible, "the lit lamp's mesh hidden while off")
    assert_true(unlit.visible, "the unlit lamp's mesh drawn while off")
    assert_true(lens.visible, "a lens of no state drawn")

    ModelRenderingServer.instance_set_channels(_instance, {HEADLIGHT_CHANNEL: DIMMED})
    assert_true(lit.visible, "the lit lamp's mesh drawn while lit")
    assert_false(unlit.visible, "the unlit lamp's mesh hidden while lit")
    assert_true(lens.visible)


## A lit lamp's glare (ModelRenderingServer.glare_set_material()): built under its light as nodes,
## shown at its light's level, hidden while the light is off; none of a light of light_glare false
func test_a_lamp_lit_has_a_glare_at_its_level() -> void:
    var material:ShaderMaterial = ShaderMaterial.new()
    ModelRenderingServer.glare_set_material(material)
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var model:Resource = ModelRenderingServer.model_load(BACKEND, LIGHTS_MODEL)
    _instance = ModelRenderingServer.instance_create(BACKEND, model, ModelRenderingServer.INSTANCER_NODES,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)
    var light:SpotLight3D = attached.find_child("Headlight", true, false) as SpotLight3D
    var glares:Array[Node] = light.get_children(true).filter(func(child:Node) -> bool: return child is MeshInstance3D)
    ModelRenderingServer.glare_set_material(null)

    assert_eq(glares.size(), 1, "a glare under its light")
    var glare:MeshInstance3D = glares[0]
    assert_eq(glare.material_override, material)
    assert_false(glare.visible, "none while the light is off")
    ModelRenderingServer.instance_set_channels(_instance, {HEADLIGHT_CHANNEL: DIMMED})
    assert_true(glare.visible)
    assert_almost_eq(float(glare.get_instance_shader_parameter("glare_level")), DIMMED, 0.001, "at its level")
    var lamp:Node = attached.find_child("CabLamp", true, false)
    assert_eq(lamp.get_children(true).filter(func(child:Node) -> bool: return child is MeshInstance3D).size(), 0,
            "none of a light of light_glare false")


## A model of a part it hides itself, saved where the backend loads it of
const HIDDEN_PART_MODEL:String = "user://scene_model_hidden_part.scn"


## A part the model hides (its KHR_node_visibility) stays hidden as it is drawn - the format's visible
## applies till it is told otherwise - and is drawn once instance_set_part_visible() shows it
func test_a_part_the_model_hides_stays_hidden_till_shown() -> void:
    var root:Node3D = Node3D.new()
    for part:Array in [["Lit", false], ["Unlit", true]]:
        var mesh:MeshInstance3D = MeshInstance3D.new()
        mesh.name = part[0]
        mesh.mesh = BoxMesh.new()
        mesh.visible = part[1]
        root.add_child(mesh)
        mesh.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, HIDDEN_PART_MODEL), OK)
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, HIDDEN_PART_MODEL),
            ModelRenderingServer.INSTANCER_NODES, ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)
    var lit:Node3D = attached.find_child("Lit", true, false) as Node3D

    assert_false(lit.visible, "hidden as the model hides it")
    assert_true((attached.find_child("Unlit", true, false) as Node3D).visible, "the other drawn")

    ModelRenderingServer.instance_set_part_visible(_instance, "Lit", true)
    assert_true(lit.visible, "drawn once shown")


## A model of nodes shown by channels (visibility_control), saved where the backend loads it of
const VISIBILITY_MODEL:String = "user://scene_model_visibility.scn"


## A node shown or hidden by its channel (the model format's visibility_control): of a logical
## channel, or while its channel equals the value given; as the model has it till its channel has a
## value; a light under a node hidden so hidden with it
func test_a_node_is_shown_or_hidden_by_its_channel() -> void:
    var root:Node3D = Node3D.new()
    var lamps:Node3D = Node3D.new()
    lamps.name = "Lamps"
    lamps.set_meta(&"extras", {"visibility_control": {"source": "lit"}})
    root.add_child(lamps)
    lamps.owner = root
    var light:OmniLight3D = OmniLight3D.new()
    light.name = "Lamp"
    lamps.add_child(light)
    light.owner = root
    var snow:MeshInstance3D = MeshInstance3D.new()
    snow.name = "Snow"
    snow.mesh = BoxMesh.new()
    snow.visible = false
    snow.set_meta(&"extras", {"visibility_control": {"source": "season", "equals": "winter"}})
    root.add_child(snow)
    snow.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, VISIBILITY_MODEL), OK)
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, VISIBILITY_MODEL),
            ModelRenderingServer.INSTANCER_NODES, ModelRenderingServer.INSTANCE_KIND_STATIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)
    var drawn_lamp:Light3D = attached.find_child("Lamp", true, false) as Light3D
    var drawn_snow:Node3D = attached.find_child("Snow", true, false) as Node3D

    assert_true(drawn_lamp.visible, "as the model has it, of no value")
    assert_false(drawn_snow.visible, "hidden as the model hides it")
    ModelRenderingServer.instance_set_channels(_instance, {"lit": false, "season": "winter"})
    assert_false(drawn_lamp.visible, "hidden with its node of a channel false")
    assert_true(drawn_snow.visible, "shown while its channel equals the value given")
    ModelRenderingServer.instance_set_channels(_instance, {"lit": true, "season": "summer"})
    assert_true(drawn_lamp.visible, "shown of a channel true")
    assert_false(drawn_snow.visible, "hidden of another value")


## A model of a hull and a hood above its front, the hood a part the player operates
## (vehicle.part.hood): picked and outlined alone, by its semantic_id
const PARTS_MODEL:String = "res://tests/fixtures/scene_model_parts.tscn"
const HOOD:String = "vehicle.part.hood"
## Down through the hood, and down through the hull's rear behind it
const OVER_HOOD:Vector3 = Vector3(0.0, RAY_LENGTH, 1.0)
const OVER_REAR:Vector3 = Vector3(0.0, RAY_LENGTH, -1.5)
## The hood's top: its node's height and half its panel's thickness [m]
const HOOD_TOP:float = 1.05


func _parts_instance(instancer:ModelRenderingServer.Instancer) -> RID:
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, PARTS_MODEL),
            instancer, ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    return _instance


func test_a_part_is_named_by_its_semantic_id_and_hit_alone() -> void:
    var instance:RID = _parts_instance(ModelRenderingServer.INSTANCER_OPTIMIZED)
    ModelRenderingServer.instance_build(instance)

    assert_true(ModelRenderingServer.instance_has_part(instance, HOOD))
    var hit:Dictionary = ModelRenderingServer.instance_part_intersect_segment(
            instance, HOOD, OVER_HOOD, OVER_HOOD * Vector3(1.0, -1.0, 1.0))
    assert_almost_eq(float(hit.get("distance", -1.0)), RAY_LENGTH - HOOD_TOP, 0.001, "its panel hit")
    assert_eq(ModelRenderingServer.instance_part_intersect_segment(
            instance, HOOD, OVER_REAR, OVER_REAR * Vector3(1.0, -1.0, 1.0)), {}, "the hull is not the hood")
    assert_false(ModelRenderingServer.instance_intersect_segment(
            instance, OVER_REAR, OVER_REAR * Vector3(1.0, -1.0, 1.0)).is_empty(), "the hull of the model hit")


func test_a_parts_overlay_is_drawn_over_its_meshes_alone() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var instance:RID = _parts_instance(ModelRenderingServer.INSTANCER_NODES)
    ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(instance)
    var outline:StandardMaterial3D = StandardMaterial3D.new()

    ModelRenderingServer.instance_set_part_material_overlay(instance, HOOD, outline)

    var panel:MeshInstance3D = attached.find_child("Panel", true, false) as MeshInstance3D
    var hull:MeshInstance3D = attached.find_child("Hull", true, false) as MeshInstance3D
    assert_eq(panel.material_overlay, outline, "the hood's panel outlined")
    assert_null(hull.material_overlay, "the hull not")
    ModelRenderingServer.instance_set_part_material_overlay(instance, HOOD, null)
    assert_null(panel.material_overlay, "taken off")


## A part turned as set (instance_set_part_rotation_control()), in place of what its model says, by its
## semantic_id - at once, and kept as the model is built anew
func test_a_part_is_turned_as_its_rotation_control_is_set() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var instance:RID = _parts_instance(ModelRenderingServer.INSTANCER_NODES)
    ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(instance)
    var hood:Node3D = attached.find_child("Hood", true, false) as Node3D

    ModelRenderingServer.instance_set_part_rotation_control(instance, HOOD,
            {"source": "part.hood.position", "axis": [1.0, 0.0, 0.0], "scale": PI / 2.0})
    ModelRenderingServer.instance_set_channels(instance, {"part.hood.position": 1.0})

    assert_true(hood.transform.basis.is_equal_approx(Basis(Vector3.RIGHT, PI / 2.0)), "a quarter turn open")
    ModelRenderingServer.instance_build(instance)
    hood = attached.find_child("Hood", true, false) as Node3D
    assert_true(hood.transform.basis.is_equal_approx(Basis(Vector3.RIGHT, PI / 2.0)), "built anew, still")


## An interior's reflection probe (the model format's reflection_probe): a probe of its box, an interior's
## of no sky and no fading at its sides, projected onto its box, captured once - at its node, built as
## nodes or optimized
const PROBE_SIZE:Vector3 = Vector3(10.5, 2.1, 1.9)


func _probe_model() -> Resource:
    var root:Node3D = Node3D.new()
    var zone:Node3D = Node3D.new()
    zone.name = "Compartment"
    zone.position = Vector3(0.0, 1.5, 0.0)
    zone.set_meta(&"extras", {"semantic_id": "vehicle.interior.reflection_probe.compartment",
            "reflection_probe": {"size": [PROBE_SIZE.x, PROBE_SIZE.y, PROBE_SIZE.z], "interior": true,
                    "box_projection": true, "update": "once"}})
    root.add_child(zone)
    zone.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    var path:String = "user://test_scene_model_probe.scn"
    assert_eq(ResourceSaver.save(scene, path), OK)
    return ModelRenderingServer.model_load(BACKEND, path)


func test_a_models_reflection_probe_is_built_at_its_node() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, _probe_model(), ModelRenderingServer.INSTANCER_NODES,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)

    var zone:Node3D = attached.find_child("Compartment", true, false) as Node3D
    var probe:ReflectionProbe = null
    for child:Node in zone.get_children(true):
        probe = child as ReflectionProbe if child is ReflectionProbe else probe
    assert_not_null(probe, "a probe under its node")
    if probe:
        assert_eq(probe.size, PROBE_SIZE)
        assert_true(probe.interior, "of no sky")
        assert_true(probe.box_projection)
        assert_eq(probe.update_mode, ReflectionProbe.UPDATE_ONCE)
        assert_eq(probe.blend_distance, 0.0, "an interior's: meeting the next at a wall hard, no faded band")
        assert_eq(probe.ambient_mode, ReflectionProbe.AMBIENT_DISABLED,
                "reflections alone: of its capture a ceiling would take the lit floor's light")


func test_a_models_reflection_probe_is_built_optimized_and_freed_with_it() -> void:
    _instance = ModelRenderingServer.instance_create(BACKEND, _probe_model(), ModelRenderingServer.INSTANCER_OPTIMIZED,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_build(_instance)
    ModelRenderingServer.instance_build(_instance)
    assert_engine_error_count(0)


## A model of lenses of no light and no channel, saved where the backend loads it of
const AMBIENT_LENS_MODEL:String = "user://scene_model_ambient_lenses.scn"


## A lens of no light and no channel of its own (a board's backlight) lit while the light of the
## surroundings is below its threshold (the model format's light_threshold) of its mode daylight
## (light_mode) and put out above it; one of none lit always, of any threshold
func test_a_lens_of_no_channel_is_lit_below_its_light_threshold() -> void:
    var root:Node3D = Node3D.new()
    # the light of the surroundings is 0-1: a threshold above it always lit, one below never
    for lens:Array in [["Dark", 2.0, "daylight"], ["Bright", -1.0, "daylight"], ["Steady", -1.0, null]]:
        var mesh:MeshInstance3D = MeshInstance3D.new()
        mesh.name = lens[0]
        mesh.mesh = BoxMesh.new()
        var extras:Dictionary = {"light_id": lens[0], "light_state": "on", "light_threshold": lens[1]}
        if lens[2]:
            extras["light_mode"] = lens[2]
        mesh.set_meta(&"extras", extras)
        root.add_child(mesh)
        mesh.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, AMBIENT_LENS_MODEL), OK)
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, AMBIENT_LENS_MODEL),
            ModelRenderingServer.INSTANCER_NODES, ModelRenderingServer.INSTANCE_KIND_STATIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)

    assert_true((attached.find_child("Dark", true, false) as Node3D).visible, "lit below its threshold")
    assert_false((attached.find_child("Bright", true, false) as Node3D).visible, "out above it")
    assert_true((attached.find_child("Steady", true, false) as Node3D).visible, "lit always of no mode")
    DirAccess.remove_absolute(ProjectSettings.globalize_path(AMBIENT_LENS_MODEL))


## A model of a wall and its windows' light layer, saved where the backend loads it of
const WINDOWS_MODEL:String = "user://scene_model_windows.scn"


## A static instance's light layer - shown, hidden and dimmed by its light as the simulation runs -
## takes the global illumination without being baked into SDFGI (GI_MODE_DYNAMIC), not to light the
## model round it after it has gone out; the rest of the model baked
func test_a_static_instance_s_light_layer_is_not_baked_into_the_global_illumination() -> void:
    var root:Node3D = Node3D.new()
    for part:Array in [["Wall", {}], ["Windows", {"light_id": "windows", "light_mode": "daylight", "light_state": "on"}]]:
        var mesh:MeshInstance3D = MeshInstance3D.new()
        mesh.name = part[0]
        mesh.mesh = BoxMesh.new()
        mesh.set_meta(&"extras", part[1])
        root.add_child(mesh)
        mesh.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, WINDOWS_MODEL), OK)
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, WINDOWS_MODEL),
            ModelRenderingServer.INSTANCER_NODES, ModelRenderingServer.INSTANCE_KIND_STATIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)

    assert_eq((attached.find_child("Windows", true, false) as GeometryInstance3D).gi_mode,
            GeometryInstance3D.GI_MODE_DYNAMIC, "the light layer not baked")
    assert_eq((attached.find_child("Wall", true, false) as GeometryInstance3D).gi_mode,
            GeometryInstance3D.GI_MODE_STATIC, "the wall baked")
    DirAccess.remove_absolute(ProjectSettings.globalize_path(WINDOWS_MODEL))


## A model of lights of groups (the model format's light_id on a light's node), saved where the
## backend loads it of
const LIGHT_GROUPS_MODEL:String = "user://scene_model_light_groups.scn"


## A light of a group and no channel of its own lit as its group is: below its threshold of the light
## of the surroundings of its group's mode daylight (light_mode), or of the channel of its group's
## light layer; a light of no group lit so of its own mode; a light of neither always lit, of any
## threshold; a group's mode a placing gives (light_mode.<light_id>) over its own; forced on or off by
## its group or its node (instance_set_lights_state()) over its mode
func test_a_light_of_a_group_is_lit_as_its_group() -> void:
    var root:Node3D = Node3D.new()
    # the light of the surroundings is 0-1: a threshold above it always lit, one below never
    var lights:Dictionary = {
        "Night": {"light_id": "lamp", "light_mode": "daylight", "light_threshold": 2.0},
        "Day": {"light_id": "sign", "light_mode": "daylight", "light_threshold": -1.0},
        "Beacon": {"light_id": "beacon"},
        "Always": {},
        "Steady": {"light_id": "steady", "light_threshold": -1.0},
        "Lone": {"light_mode": "daylight", "light_threshold": -1.0},
    }
    for light_name:String in lights:
        var light:SpotLight3D = SpotLight3D.new()
        light.name = light_name
        light.set_meta(&"extras", lights[light_name])
        root.add_child(light)
        light.owner = root
    var lens:MeshInstance3D = MeshInstance3D.new()
    lens.name = "BeaconLens"
    lens.mesh = BoxMesh.new()
    lens.set_meta(&"extras", {"light_id": "beacon", "light_control": {"source": "beacon.level", "default": 0.0}})
    root.add_child(lens)
    lens.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, LIGHT_GROUPS_MODEL), OK)
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, LIGHT_GROUPS_MODEL),
            ModelRenderingServer.INSTANCER_NODES, ModelRenderingServer.INSTANCE_KIND_STATIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)

    assert_true((attached.find_child("Night", true, false) as Light3D).visible, "lit below its threshold")
    assert_false((attached.find_child("Day", true, false) as Light3D).visible, "out above it")
    assert_false((attached.find_child("Beacon", true, false) as Light3D).visible, "out of its layer's channel")
    assert_true((attached.find_child("Always", true, false) as Light3D).visible, "of no group always lit")
    assert_true((attached.find_child("Steady", true, false) as Light3D).visible, "lit always of no mode")
    assert_false((attached.find_child("Lone", true, false) as Light3D).visible, "of no group out above its own")
    ModelRenderingServer.instance_set_channels(_instance, {"beacon.level": 1.0})
    assert_true((attached.find_child("Beacon", true, false) as Light3D).visible, "lit as its layer's channel is set")
    ModelRenderingServer.instance_set_channels(_instance, {"beacon.level": 1.0, "light_mode.sign": "manual"})
    assert_true((attached.find_child("Day", true, false) as Light3D).visible, "of the mode its placing gives")
    # forced on or off - an editor's preview - by its group or its node, over its mode
    ModelRenderingServer.instance_set_lights_state(_instance, {"lamp": false, "Lone": true})
    assert_false((attached.find_child("Night", true, false) as Light3D).visible, "its group forced off")
    assert_true((attached.find_child("Lone", true, false) as Light3D).visible, "its node forced on")
    ModelRenderingServer.instance_set_lights_state(_instance, {})
    assert_true((attached.find_child("Night", true, false) as Light3D).visible, "of its mode again")
    DirAccess.remove_absolute(ProjectSettings.globalize_path(LIGHT_GROUPS_MODEL))


## A light of hours lit in the dark within them alone, past midnight too; a blinking one lit for its
## share of each period of the simulation's time
func test_a_light_of_hours_or_blinking_is_lit_as_its_mode_says() -> void:
    var root:Node3D = Node3D.new()
    var time:float = SimulationServer.simulation_get_time()
    # a blinking one's period a second, lit for its share of it: lit now of a share past now, out
    # of one before it
    var share:float = fmod(time, 1.0)
    var lights:Dictionary = {
        "Within": {"light_mode": "hours", "light_threshold": 2.0, "light_hours": [10, 14]},
        "Past": {"light_mode": "hours", "light_threshold": 2.0, "light_hours": [20, 4]},
        "On": {"light_mode": "blink", "light_blink": {"period": 1.0, "ratio": minf(share + 0.4, 1.0)}},
        "Off": {"light_mode": "blink", "light_blink": {"period": 1.0, "ratio": maxf(share - 0.4, 0.0)}},
    }
    for light_name:String in lights:
        var light:SpotLight3D = SpotLight3D.new()
        light.name = light_name
        light.set_meta(&"extras", lights[light_name])
        root.add_child(light)
        light.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, LIGHT_GROUPS_MODEL), OK)
    var previous:float = SimulationServer.time_of_day
    SimulationServer.time_of_day = 12.0
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, LIGHT_GROUPS_MODEL),
            ModelRenderingServer.INSTANCER_NODES, ModelRenderingServer.INSTANCE_KIND_STATIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)
    SimulationServer.time_of_day = previous

    assert_true((attached.find_child("Within", true, false) as Light3D).visible, "lit within its hours")
    assert_false((attached.find_child("Past", true, false) as Light3D).visible, "out past them")
    assert_true((attached.find_child("On", true, false) as Light3D).visible, "lit for its share of its period")
    assert_false((attached.find_child("Off", true, false) as Light3D).visible, "out past it")
    DirAccess.remove_absolute(ProjectSettings.globalize_path(LIGHT_GROUPS_MODEL))


## A static instance's light (a scenery's lamp) of the scenery's brightness and fog, a dynamic one's (a
## vehicle's lamp) of its model's own
func test_a_scenery_s_lamp_is_of_the_scenery_s_brightness_and_a_vehicle_s_of_its_own() -> void:
    var root:Node3D = Node3D.new()
    var light:SpotLight3D = SpotLight3D.new()
    light.name = "Lamp"
    light.light_energy = 0.5
    root.add_child(light)
    light.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, LIGHT_GROUPS_MODEL), OK)
    var model:Resource = ModelRenderingServer.model_load(BACKEND, LIGHT_GROUPS_MODEL)
    var energies:Dictionary = {}
    for kind:int in [ModelRenderingServer.INSTANCE_KIND_STATIC, ModelRenderingServer.INSTANCE_KIND_DYNAMIC]:
        var attached:Node3D = Node3D.new()
        add_child_autofree(attached)
        var instance:RID = ModelRenderingServer.instance_create(BACKEND, model, ModelRenderingServer.INSTANCER_NODES, kind)
        ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())
        ModelRenderingServer.instance_build(instance)
        energies[kind] = (attached.find_child("Lamp", true, false) as Light3D)
        assert_not_null(energies[kind])
        if energies[kind]:
            energies[kind] = [(energies[kind] as Light3D).light_energy, (energies[kind] as Light3D).light_volumetric_fog_energy]
        ModelRenderingServer.instance_free(instance)
    var scenery:float = ProjectSettings.get_setting("reloaded/scenery/lights/energy")
    assert_almost_eq(float(energies[ModelRenderingServer.INSTANCE_KIND_STATIC][0]), 0.5 * scenery, 0.001, "a scenery's lamp brighter")
    assert_almost_eq(float(energies[ModelRenderingServer.INSTANCE_KIND_STATIC][1]),
            float(ProjectSettings.get_setting("reloaded/scenery/lights/volumetric_fog_energy")), 0.001, "lighting the fog")
    assert_almost_eq(float(energies[ModelRenderingServer.INSTANCE_KIND_DYNAMIC][0]), 0.5, 0.001, "a vehicle's lamp its own")
    DirAccess.remove_absolute(ProjectSettings.globalize_path(LIGHT_GROUPS_MODEL))


## The lights the backend made in the RenderingServer, as ModelRenderingServer lists them: of an
## instance built optimized - where they stand, lit or out, their shadows, energy and range as set -,
## none of one built as nodes (its lights are the tree's Light3D nodes)
const LISTED_LAMP_ENERGY:float = 0.5
const LISTED_LAMP_RANGE:float = 12.0
const LISTED_PLACE:Vector3 = Vector3(10.0, 0.0, 0.0)
const LISTED_LAMP_ORIGIN:Vector3 = Vector3(0.0, 3.0, 0.0)


func test_the_lights_made_are_listed_as_set() -> void:
    var root:Node3D = Node3D.new()
    var lamp:SpotLight3D = SpotLight3D.new()
    lamp.name = "Lamp"
    lamp.light_energy = LISTED_LAMP_ENERGY
    lamp.spot_range = LISTED_LAMP_RANGE
    lamp.shadow_enabled = true
    lamp.position = LISTED_LAMP_ORIGIN
    root.add_child(lamp)
    lamp.owner = root
    # the light of the surroundings is 0-1: a threshold below it never lit
    var night:OmniLight3D = OmniLight3D.new()
    night.name = "Night"
    night.set_meta(&"extras", {"light_mode": "daylight", "light_threshold": -1.0})
    root.add_child(night)
    night.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, LIGHT_GROUPS_MODEL), OK)
    var model:Resource = ModelRenderingServer.model_load(BACKEND, LIGHT_GROUPS_MODEL)
    var scenario:RID = get_tree().root.world_3d.scenario
    _instance = ModelRenderingServer.instance_create(BACKEND, model, ModelRenderingServer.INSTANCER_OPTIMIZED,
            ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_set_scenario(_instance, scenario)
    ModelRenderingServer.instance_set_transform(_instance, Transform3D(Basis(), LISTED_PLACE))
    ModelRenderingServer.instance_build(_instance)
    var listed:Dictionary = {}
    for light:Dictionary in ModelRenderingServer.light_get_list():
        if light["instance"] == _instance:
            listed[light["light"]] = light

    assert_eq(listed.keys().size(), 2, "both of its lights")
    var spot:Dictionary = listed.get("Lamp", {})
    assert_eq(spot.get("backend"), String(BACKEND), "of its backend")
    assert_eq(spot.get("model"), LIGHT_GROUPS_MODEL, "of its model")
    assert_eq(spot.get("type"), RenderingServer.LIGHT_SPOT, "a spot")
    assert_eq(spot.get("scenario"), scenario, "in the instance's scenario")
    assert_eq(spot.get("position"), LISTED_PLACE + LISTED_LAMP_ORIGIN, "where its node stands in the scenario")
    assert_true(spot.get("visible", false), "lit, of no mode")
    assert_true(spot.get("shadow", false), "casting shadows as its node")
    assert_almost_eq(float(spot.get("energy", 0.0)), LISTED_LAMP_ENERGY, 0.001, "a vehicle's lamp its own energy")
    assert_almost_eq(float(spot.get("range", 0.0)), LISTED_LAMP_RANGE, 0.001, "its range")
    var omni:Dictionary = listed.get("Night", {})
    assert_eq(omni.get("type"), RenderingServer.LIGHT_OMNI, "an omni")
    assert_false(omni.get("visible", true), "out above its threshold")
    assert_false(omni.get("shadow", true), "no shadows")
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_set_instancer(_instance, ModelRenderingServer.INSTANCER_NODES)
    assert_false(ModelRenderingServer.light_get_list().any(
            func(light:Dictionary) -> bool: return light["instance"] == _instance), "none built as nodes")
    DirAccess.remove_absolute(ProjectSettings.globalize_path(LIGHT_GROUPS_MODEL))


## A model of a sound of a channel (the model format's sound_control): a bell played as `play` says
const SOUND_MODEL:String = "user://scene_model_sound.scn"
const SOUND_CHANNEL:String = "bell.level"
## Where the instance of the bell stands
const SOUND_PLACE:Transform3D = Transform3D(Basis.IDENTITY, Vector3(3.0, 0.0, -2.0))


func _sound_instance(play:String, looped:bool, default_value:float = 0.0,
        instancer:ModelRenderingServer.Instancer = ModelRenderingServer.INSTANCER_NODES, source:String = SOUND_CHANNEL,
        layer:Dictionary = {}) -> SfxPlayer3D:
    var sound:AudioStreamWAV = AudioStreamWAV.new()
    sound.format = AudioStreamWAV.FORMAT_16_BITS
    sound.mix_rate = 8000
    var data:PackedByteArray = PackedByteArray()
    # a tenth of a second
    data.resize(1600)
    sound.data = data
    var root:Node3D = Node3D.new()
    var bell:Node3D = Node3D.new()
    bell.name = "Bell"
    if play:
        bell.set_meta(&"extras", {"sound_control": {"source": source, "default": default_value, "play": play}})
    bell.set_meta(&"sounds", [{"stream": sound, "source": {"loop": looped}, "emitter": {"positional": {}}}])
    root.add_child(bell)
    bell.owner = root
    # a light layer of `layer`'s extras beside it
    if layer:
        var leds:MeshInstance3D = MeshInstance3D.new()
        leds.name = "Leds"
        leds.mesh = BoxMesh.new()
        leds.set_meta(&"extras", layer)
        root.add_child(leds)
        leds.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, SOUND_MODEL), OK)
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, SOUND_MODEL),
            instancer, ModelRenderingServer.INSTANCE_KIND_STATIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_set_transform(_instance, SOUND_PLACE)
    ModelRenderingServer.instance_build(_instance)
    DirAccess.remove_absolute(ProjectSettings.globalize_path(SOUND_MODEL))
    if instancer == ModelRenderingServer.INSTANCER_OPTIMIZED:
        var holder:Node = get_tree().root.get_node_or_null(^"ModelSounds")
        for found:Node in holder.get_children(true) if holder else []:
            return found
        return null
    var bell_made:Node = attached.find_child("Bell", true, false)
    for child:Node in bell_made.get_children(true) if bell_made else []:
        if child is SfxPlayer3D:
            return child
    return null


func _channel_set(value:float) -> void:
    ModelRenderingServer.instance_set_channels(_instance, {SOUND_CHANNEL: value})
    await wait_process_frames(3)


## "nonzero" looped: played while its channel is not 0, on past its file's length, as loud as it;
## stopped at 0
func test_a_looped_sound_plays_while_its_channel_is_not_zero() -> void:
    var player:SfxPlayer3D = _sound_instance("nonzero", true)
    assert_not_null(player, "its gnd-sfx player")
    assert_false(player.is_playing(&"sound"), "silent of its channel at 0")
    await _channel_set(0.5)
    await wait_seconds(0.35)
    assert_true(player.is_playing(&"sound"), "on past its file's length, looped")
    assert_almost_eq(player.get_parameter(&"level"), 0.5, 0.0001, "as loud as its channel")
    await _channel_set(0.0)
    assert_false(player.is_playing(&"sound"), "stopped at 0")


## "nonzero" of no loop: started as its channel rises of 0 and played to its end, not stopped at 0
func test_a_one_shot_sound_starts_as_its_channel_comes_on_and_plays_to_its_end() -> void:
    var player:SfxPlayer3D = _sound_instance("nonzero", false)
    await _channel_set(1.0)
    assert_true(player.is_playing(&"sound"), "started")
    await _channel_set(0.0)
    assert_true(player.is_playing(&"sound"), "not stopped at 0")
    await wait_seconds(0.3)
    assert_false(player.is_playing(&"sound"), "to its end")


## "zero": played while its channel is 0, fully, stopped above it
func test_a_sound_plays_while_its_channel_is_zero() -> void:
    var player:SfxPlayer3D = _sound_instance("zero", true)
    await _channel_set(0.0)
    assert_true(player.is_playing(&"sound"), "played at 0")
    assert_almost_eq(player.get_parameter(&"level"), 1.0, 0.0001, "fully")
    await _channel_set(0.4)
    assert_false(player.is_playing(&"sound"), "stopped above 0")


## "always" played whatever its channel, fully; "never" never
func test_a_sound_always_or_never_played() -> void:
    var always:SfxPlayer3D = _sound_instance("always", true)
    await _channel_set(0.0)
    assert_true(always.is_playing(&"sound"), "always played")
    assert_almost_eq(always.get_parameter(&"level"), 1.0, 0.0001, "fully")
    ModelRenderingServer.instance_free(_instance)
    var never:SfxPlayer3D = _sound_instance("never", true, 1.0)
    await _channel_set(1.0)
    assert_false(never.is_playing(&"sound"), "never played")


## A sound played once as its channel rises of 0, not again while it stays on, again at the next rise
func test_a_sound_plays_once_as_its_channel_rises() -> void:
    var player:SfxPlayer3D = _sound_instance("rising", false)
    await _channel_set(1.0)
    assert_true(player.is_playing(&"sound"), "played as it rose")
    await wait_seconds(0.3)
    assert_false(player.is_playing(&"sound"), "once, to its end")
    await _channel_set(0.8)
    assert_false(player.is_playing(&"sound"), "not again while on")
    ModelRenderingServer.instance_set_channels(_instance, {SOUND_CHANNEL: 0.0})
    await _channel_set(1.0)
    assert_true(player.is_playing(&"sound"), "again at the next rise")


## A sound played once as its channel falls to 0, as loud as it was
func test_a_sound_plays_once_as_its_channel_falls() -> void:
    var player:SfxPlayer3D = _sound_instance("falling", false)
    await _channel_set(0.6)
    assert_false(player.is_playing(&"sound"), "not as it rose")
    await _channel_set(0.0)
    assert_true(player.is_playing(&"sound"), "played as it fell")
    assert_almost_eq(player.get_parameter(&"level"), 0.6, 0.0001, "as loud as it was")


## A hidden instance's sounds silent
func test_a_hidden_instance_s_sound_is_silent() -> void:
    var player:SfxPlayer3D = _sound_instance("always", true)
    await _channel_set(0.0)
    assert_true(player.is_playing(&"sound"), "played")
    ModelRenderingServer.instance_set_visible(_instance, false)
    await wait_process_frames(3)
    assert_false(player.is_playing(&"sound"), "silent hidden")


## A sound of no channel made, never played by the model: its player's own to play
func test_a_sound_of_no_channel_is_played_only_as_told() -> void:
    var player:SfxPlayer3D = _sound_instance("", true)
    assert_not_null(player, "its player made")
    await _channel_set(1.0)
    assert_false(player.is_playing(&"sound"), "not by a channel")
    player.play(&"sound")
    await _channel_set(0.0)
    assert_true(player.is_playing(&"sound"), "played as told, not stopped by a channel")


## A sound of an instance of no nodes (optimized) played as well, where its node stands
func test_a_sound_of_an_instance_of_no_nodes_plays_where_its_node_stands() -> void:
    var player:SfxPlayer3D = _sound_instance("nonzero", true, 0.0, ModelRenderingServer.INSTANCER_OPTIMIZED)
    assert_not_null(player, "its gnd-sfx player")
    assert_almost_eq(player.global_position, SOUND_PLACE.origin, Vector3.ONE * 0.001, "where the instance stands")
    await _channel_set(1.0)
    assert_true(player.is_playing(&"sound"), "played of its channel")
    ModelRenderingServer.instance_free(_instance)
    _instance = RID()
    await wait_process_frames(2)
    assert_false(is_instance_valid(player), "freed with the instance")


## A sound of a light group's channel (light.<light_id>) played as the backend lights the group: on
## rising as its layer comes on of the layer's own channel, a layer lit of the light of the
## surroundings heard from the start
func test_a_sound_plays_as_its_light_group_is_lit() -> void:
    var player:SfxPlayer3D = _sound_instance("rising", false, 0.0, ModelRenderingServer.INSTANCER_NODES,
            "light.leds", {"light_id": "leds", "light_control": {"source": "board.power", "default": 0.0}})
    await wait_process_frames(3)
    assert_false(player.is_playing(&"sound"), "silent while its group is out")
    ModelRenderingServer.instance_set_channels(_instance, {"board.power": 1.0})
    await wait_process_frames(3)
    assert_true(player.is_playing(&"sound"), "started as its group comes on")
    assert_eq(ModelRenderingServer.instance_get_own_channels(_instance), {"light.leds": 1.0}, "its group's told")
    ModelRenderingServer.instance_free(_instance)
    _instance = RID()

    var dusk:SfxPlayer3D = _sound_instance("nonzero", true, 0.0, ModelRenderingServer.INSTANCER_NODES,
            "light.leds", {"light_id": "leds", "light_mode": "daylight", "light_threshold": 2.0})
    await wait_process_frames(3)
    assert_true(dusk.is_playing(&"sound"), "played while its group is lit of the light of the surroundings")
    ModelRenderingServer.instance_free(_instance)
    _instance = RID()

    var day:SfxPlayer3D = _sound_instance("nonzero", true, 0.0, ModelRenderingServer.INSTANCER_NODES,
            "light.leds", {"light_id": "leds", "light_mode": "daylight", "light_threshold": -1.0})
    await wait_process_frames(3)
    assert_false(day.is_playing(&"sound"), "silent while it is out of the light of the surroundings")



## A model of a part repeated (the model format's repeat): a start, a middle module of a step along
## +X and an end after it, saved where the backend loads it of
const REPEAT_MODEL:String = "user://scene_model_repeat.scn"
## The middle module's step [m] and the count the model gives
const REPEAT_PITCH:float = 1.0
const REPEAT_MODEL_COUNT:int = 3
const REPEAT_SET_COUNT:int = 5


func _repeat_model() -> Resource:
    var root:Node3D = Node3D.new()
    for part:Array in [["Start", -0.5, {"repeat": "start"}],
            ["Module", 0.5, {"repeat": "middle", "repeat_pitch": REPEAT_PITCH, "repeat_axis": "+X",
                    "repeat_count": REPEAT_MODEL_COUNT}],
            ["End", 1.5, {"repeat": "end"}]]:
        var mesh:MeshInstance3D = MeshInstance3D.new()
        mesh.name = part[0]
        mesh.mesh = BoxMesh.new()
        mesh.position = Vector3(part[1], 0.0, 0.0)
        mesh.set_meta(&"extras", part[2])
        root.add_child(mesh)
        mesh.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, REPEAT_MODEL), OK)
    return ModelRenderingServer.model_load(BACKEND, REPEAT_MODEL)


## A part repeated drawn as many times as the model gives, its end after the last copy, the
## instance's bounds to it; as many as the instance sets in place of them, the end moved along
func test_a_part_repeated_is_drawn_as_many_times_as_given_or_set() -> void:
    var model:Resource = _repeat_model()
    for instancer:int in [ModelRenderingServer.INSTANCER_OPTIMIZED, ModelRenderingServer.INSTANCER_NODES]:
        var attached:Node3D = Node3D.new()
        add_child_autofree(attached)
        _instance = ModelRenderingServer.instance_create(BACKEND, model, instancer,
                ModelRenderingServer.INSTANCE_KIND_STATIC)
        ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
        ModelRenderingServer.instance_build(_instance)

        # the start's box from -1 and the end's to +2, the end moved by two steps more
        var bounds:AABB = ModelRenderingServer.instance_get_aabb(_instance)
        assert_almost_eq(bounds.size.x, 3.0 + REPEAT_PITCH * (REPEAT_MODEL_COUNT - 1), 0.001,
                "to the end after the model's count")
        if instancer == ModelRenderingServer.INSTANCER_NODES:
            var end:Node3D = attached.find_child("End", true, false)
            assert_almost_eq(end.position.x, 1.5 + REPEAT_PITCH * (REPEAT_MODEL_COUNT - 1), 0.001, "its end moved")
        ModelRenderingServer.instance_set_repeat_count(_instance, REPEAT_SET_COUNT)
        bounds = ModelRenderingServer.instance_get_aabb(_instance)
        assert_almost_eq(bounds.size.x, 3.0 + REPEAT_PITCH * (REPEAT_SET_COUNT - 1), 0.001, "to the count set")
        if instancer == ModelRenderingServer.INSTANCER_NODES:
            # the model built anew of the count set, the one before going
            var built:Node = attached.get_children().filter(func(child:Node) -> bool:
                return not child.is_queued_for_deletion()).back()
            var moved:Node3D = built.find_child("End", true, false)
            assert_almost_eq(moved.position.x, 1.5 + REPEAT_PITCH * (REPEAT_SET_COUNT - 1), 0.001,
                    "its end moved along")
        ModelRenderingServer.instance_free(_instance)
        _instance = RID()
    DirAccess.remove_absolute(ProjectSettings.globalize_path(REPEAT_MODEL))


## A folder outside the project and a glTF model in it of no import of its own - an area light casting shadows - the
## name a backend of the folder is registered as, and the light's rectangle [m]
const GLTF_DIR:String = "user://scene_model_gltf"
const GLTF_MODEL:String = "lamp.gltf"
const GLTF_BACKEND:StringName = &"scene_model_gltf"
const GLTF_AREA_SIZE:Vector2 = Vector2(10.2, 1.4)


func test_a_gltf_file_of_no_import_is_read_as_a_scene() -> void:
    var dir:String = ProjectSettings.globalize_path(GLTF_DIR)
    DirAccess.make_dir_recursive_absolute(dir)
    var gltf:Dictionary = {
        "asset": {"version": "2.0"},
        "extensionsUsed": ["KHR_lights_punctual"],
        "extensions": {"KHR_lights_punctual": {"lights": [{"type": "point", "intensity": 1300.0}]}},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "Lamp", "extensions": {"KHR_lights_punctual": {"light": 0}},
                "extras": {"light_shape": "area", "area_size": [GLTF_AREA_SIZE.x, GLTF_AREA_SIZE.y],
                        "light_shadows": true}}],
    }
    var file:FileAccess = FileAccess.open(dir.path_join(GLTF_MODEL), FileAccess.WRITE)
    file.store_string(JSON.stringify(gltf))
    file.close()
    var backend:SceneModelRenderingBackend = SceneModelRenderingBackend.new()
    backend.model_dir = dir
    ModelRenderingServer.backend_register(GLTF_BACKEND, backend.get_instance_id())

    var model:PackedScene = ModelRenderingServer.model_load(GLTF_BACKEND, GLTF_MODEL) as PackedScene
    assert_not_null(model, "read as a scene")
    if model:
        var root:Node = model.instantiate()
        var lamp:AreaLight3D = root.find_child("Lamp", true, false) as AreaLight3D
        assert_not_null(lamp, "its light made by the extensions registered, as an import makes it")
        if lamp:
            assert_eq(lamp.area_size, GLTF_AREA_SIZE, "of its rectangle")
            assert_true(lamp.shadow_enabled, "casting shadows")
        root.free()
        assert_same(ModelRenderingServer.model_load(GLTF_BACKEND, GLTF_MODEL), model, "read once while it is used")
    ModelRenderingServer.backend_unregister(GLTF_BACKEND, backend.get_instance_id())
    backend.free()
    DirAccess.remove_absolute(dir.path_join(GLTF_MODEL))
    DirAccess.remove_absolute(dir)
