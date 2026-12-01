extends ReloadedGutTest

## A vehicle's interactive parts by channels: VehicleServer keeps the level a part's channel is set
## to, a click steps it through the part's states; a model's node of a rotation_control of a time
## (ModelRenderingServer) moves there over that time by the simulation's time, standing while the
## simulation does; the model gives the parts a player operates (its interaction)

const BACKEND:StringName = &"scene"
const MODEL:String = "user://test_interactive_part.scn"
const HATCH:StringName = &"vehicle.part.hatch"
const CHANNEL:StringName = &"part.hatch.position"
const CAPTION:String = "Hatch"
## The hatch's turn open [rad] about Y, its time from closed to open [s]
const OPEN_TURN:float = PI / 2.0
const OPERATING_TIME:float = 2.0
## A shutter of three positions: closed, half open, open
const SHUTTER_STATES:int = 3

var _vehicle:RID = RID()
var _instance:RID = RID()
var _attached:Node3D = null


func before_each() -> void:
    _vehicle = VehicleServer.vehicle_create()
    var root:Node3D = Node3D.new()
    var hatch:MeshInstance3D = MeshInstance3D.new()
    hatch.name = "Hatch"
    hatch.mesh = BoxMesh.new()
    hatch.set_meta(&"extras", {
        "semantic_id": String(HATCH),
        "rotation_control": {"source": String(CHANNEL), "axis": [0.0, 1.0, 0.0], "scale": OPEN_TURN,
                "time": OPERATING_TIME},
        "interaction": {"caption": CAPTION, "states": 2},
    })
    root.add_child(hatch)
    hatch.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, MODEL), OK)
    _attached = Node3D.new()
    add_child_autofree(_attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, MODEL),
            ModelRenderingServer.INSTANCER_NODES, ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, _attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)


func after_each() -> void:
    ModelRenderingServer.instance_free(_instance)
    VehicleServer.vehicle_free(_vehicle)


func _hatch_turn() -> float:
    var hatch:Node3D = _attached.find_child("Hatch", true, false) as Node3D
    return hatch.transform.basis.get_euler().y


func test_a_channel_s_level_is_kept_and_announced_once() -> void:
    watch_signals(VehicleServer)

    VehicleServer.interactive_part_channel_set_level(_vehicle, CHANNEL, 1.0)
    VehicleServer.interactive_part_channel_set_level(_vehicle, CHANNEL, 1.0)

    assert_eq(VehicleServer.interactive_part_channel_get_levels(_vehicle), {CHANNEL: 1.0})
    assert_signal_emit_count(VehicleServer, "interactive_part_channel_level_changed", 1, "not again for the same level")


func test_a_click_steps_a_channel_through_its_part_s_states_and_back() -> void:
    var levels:Array[float] = []
    for click:int in SHUTTER_STATES:
        VehicleServer.interactive_part_channel_step(_vehicle, CHANNEL, SHUTTER_STATES)
        levels.append(VehicleServer.interactive_part_channel_get_levels(_vehicle)[CHANNEL])

    assert_eq(levels, [0.5, 1.0, 0.0] as Array[float])


func test_the_model_gives_the_parts_a_player_operates() -> void:
    var parts:Dictionary = ModelRenderingServer.instance_get_interactive_parts(_instance)

    assert_true(parts.has(HATCH), "by its semantic_id")
    assert_eq(parts[HATCH]["caption"], CAPTION)
    assert_eq(parts[HATCH]["states"], 2)
    assert_eq(parts[HATCH]["source"], CHANNEL)
    assert_eq(parts[HATCH]["default"], 0.0, "standing at its control's default")


func test_a_part_moves_to_its_channel_over_its_time_by_the_simulation() -> void:
    await wait_process_frames(1)
    ModelRenderingServer.instance_set_channels(_instance, {CHANNEL: 1.0})
    await wait_process_frames(2)
    assert_almost_eq(_hatch_turn(), 0.0, 0.001, "standing while the simulation does")

    await step(ticks(OPERATING_TIME / 2.0))
    assert_almost_eq(_hatch_turn(), OPEN_TURN / 2.0, 0.05, "half open after half its time")
    await step(ticks(OPERATING_TIME))
    assert_almost_eq(_hatch_turn(), OPEN_TURN, 0.001, "open after its time")



## A part of an easing (its control's, Math::ease()) moving by its curve: soft at the start of 2, a
## quarter of the way at half its time; there at its time all the same
func test_a_part_moves_by_its_easing_over_its_time() -> void:
    var hatch:Node3D = _attached.find_child("Hatch", true, false) as Node3D
    ModelRenderingServer.instance_free(_instance)
    var root:Node3D = Node3D.new()
    var eased:MeshInstance3D = MeshInstance3D.new()
    eased.name = "Hatch"
    eased.mesh = BoxMesh.new()
    eased.set_meta(&"extras", {
        "semantic_id": String(HATCH),
        "rotation_control": {"source": String(CHANNEL), "axis": [0.0, 1.0, 0.0], "scale": OPEN_TURN,
                "time": OPERATING_TIME, "easing": 2.0},
        "interaction": {"caption": CAPTION, "states": 2},
    })
    root.add_child(eased)
    eased.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, MODEL), OK)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, MODEL),
            ModelRenderingServer.INSTANCER_NODES, ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, _attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)
    await wait_process_frames(1)
    ModelRenderingServer.instance_set_channels(_instance, {CHANNEL: 1.0})

    await step(ticks(OPERATING_TIME / 2.0))
    assert_almost_eq(_hatch_turn(), OPEN_TURN * 0.25, 0.05, "a quarter of the way at half its time")
    await step(ticks(OPERATING_TIME))
    assert_almost_eq(_hatch_turn(), OPEN_TURN, 0.001, "open after its time")
