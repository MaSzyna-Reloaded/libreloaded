extends ReloadedGutTest

## The scenery's pointer (SceneryHUDMouseServer) takes a part of a model only where nothing stands in
## front of it - its own model neither: a wall of the body hides the door behind it

const BACKEND:StringName = &"scene"
const MODEL:String = "user://test_scenery_mouse_occlusion.scn"
const DOOR:StringName = &"vehicle.part.door"
## The camera's place, looking down -Z at the wall and the door behind it, or past the wall's side
const FRONT_OF_WALL:Vector3 = Vector3(0.0, 0.0, 5.0)
const BESIDE_WALL:Vector3 = Vector3(3.0, 0.0, 5.0)

var _instance:RID = RID()
var _camera:Camera3D = null


func before_each() -> void:
    var root:Node3D = Node3D.new()
    var wall:MeshInstance3D = MeshInstance3D.new()
    wall.name = "Wall"
    var wall_mesh:BoxMesh = BoxMesh.new()
    wall_mesh.size = Vector3(2.0, 2.0, 0.1)
    wall.mesh = wall_mesh
    root.add_child(wall)
    wall.owner = root
    var door:MeshInstance3D = MeshInstance3D.new()
    door.name = "Door"
    door.mesh = BoxMesh.new()
    door.position = Vector3(0.0, 0.0, -2.0)
    door.set_meta(&"extras", {"semantic_id": String(DOOR), "interaction": {"caption": "Door"}})
    root.add_child(door)
    door.owner = root
    # a second door beside the wall, seen past it
    var side_door:MeshInstance3D = MeshInstance3D.new()
    side_door.name = "SideDoor"
    side_door.mesh = BoxMesh.new()
    side_door.position = Vector3(3.0, 0.0, -2.0)
    side_door.set_meta(&"extras", {"semantic_id": "vehicle.part.side_door", "interaction": {"caption": "Side"}})
    root.add_child(side_door)
    side_door.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, MODEL), OK)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, MODEL),
            ModelRenderingServer.INSTANCER_OPTIMIZED, ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_build(_instance)
    _camera = Camera3D.new()
    add_child_autofree(_camera)
    _camera.make_current()
    SceneryHUDMouseServer.mouse_set_camera(_camera.get_instance_id())
    SceneryHUDMouseServer.mouse_set_active(true)


func after_each() -> void:
    SceneryHUDMouseServer.mouse_set_active(false)
    ModelRenderingServer.instance_free(_instance)


func _hover_from(place:Vector3) -> RID:
    _camera.position = place
    var motion:InputEventMouseMotion = InputEventMouseMotion.new()
    motion.position = _camera.get_viewport().get_visible_rect().size / 2.0
    SceneryHUDMouseServer.mouse_input(motion)
    return SceneryHUDMouseServer.pickable_get_hovered()


func test_a_part_behind_a_wall_of_its_own_model_is_not_taken() -> void:
    var door:RID = SceneryHUDMouseServer.part_pickable_create(_instance, DOOR, "Door", func() -> void: pass)
    var side:RID = SceneryHUDMouseServer.part_pickable_create(_instance, &"vehicle.part.side_door", "Side",
            func() -> void: pass)

    assert_eq(_hover_from(FRONT_OF_WALL), RID(), "the door hidden by the wall")
    assert_eq(_hover_from(BESIDE_WALL), side, "the door seen past the wall taken")
    SceneryHUDMouseServer.pickable_free(door)
    SceneryHUDMouseServer.pickable_free(side)
