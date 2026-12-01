extends ReloadedGutTest

## A vehicle's interactive parts operated one way: each part a RID of the vehicle with an id; operating
## it - a click, or the vehicle's command interactive_part_operate(id), as the Console sends it - does
## its data's operation to its target: a part of no operation toggles its own channel, opens or closes
## it by the generic operations; an operation a component registers is done to the part its target
## names by the first handler that does it

const HATCH:StringName = &"hatch"
const HATCH_CHANNEL:StringName = &"part.hatch.position"
const BUTTON:StringName = &"hatch_button"
const RING:StringName = &"ring"
const OPERATE_COMMAND:StringName = &"interactive_part_operate"
const TOGGLE:StringName = &"toggle"

var _vehicle:RID = RID()
var _controller:RID = RID()
var _rung:Array[Array] = []


func before_each() -> void:
    _rung.clear()
    _vehicle = VehicleServer.vehicle_create()
    _controller = VehicleServer.controller_create()
    RoadVehicleServer.vehicle_attach(_vehicle)
    VehicleServer.controller_configure(_controller, RoadVehicleController.new())
    VehicleServer.vehicle_bind_controller(_vehicle, _controller)


func after_each() -> void:
    VehicleServer.vehicle_free(_vehicle)
    VehicleServer.controller_free(_controller)


func _hatch() -> RID:
    return VehicleServer.interactive_part_create(_vehicle, HATCH,
            {"caption": "Hatch", "states": 2, "source": String(HATCH_CHANNEL)})


func _ring(target:StringName, part:StringName) -> bool:
    _rung.append([target, part])
    return true


func test_a_part_is_known_by_its_rid_and_its_id() -> void:
    var hatch:RID = _hatch()

    assert_eq(VehicleServer.interactive_part_list(_vehicle), [hatch])
    assert_eq(VehicleServer.interactive_part_get_id(_vehicle, hatch), HATCH)
    assert_eq(VehicleServer.interactive_part_get_rid_by_id(_vehicle, HATCH), hatch)
    assert_eq(VehicleServer.interactive_part_get_channel(_vehicle, hatch), HATCH_CHANNEL)
    assert_eq(VehicleServer.interactive_part_get_operation(_vehicle, hatch), TOGGLE, "of no operation given")
    assert_eq(VehicleServer.interactive_part_get_target(_vehicle, hatch), HATCH, "itself of no target given")
    VehicleServer.interactive_part_free(_vehicle, hatch)
    assert_eq(VehicleServer.interactive_part_list(_vehicle), [])


func test_operating_a_part_of_no_operation_toggles_its_channel() -> void:
    var hatch:RID = _hatch()

    VehicleServer.interactive_part_operate(_vehicle, hatch)
    assert_eq(VehicleServer.interactive_part_channel_get_levels(_vehicle), {HATCH_CHANNEL: 1.0}, "open")
    VehicleServer.vehicle_send_command(_vehicle, OPERATE_COMMAND, HATCH)
    assert_eq(VehicleServer.interactive_part_channel_get_levels(_vehicle), {HATCH_CHANNEL: 0.0}, "closed by the command")


func test_an_operation_a_vehicle_does_is_done_to_its_parts_target() -> void:
    _hatch()
    var controller:VehicleController = VehicleServer.vehicle_get_controller(_vehicle)
    controller.register_interactive_part_operation(RING, _ring)
    var button:RID = VehicleServer.interactive_part_create(_vehicle, BUTTON,
            {"caption": "Ring", "operation": String(RING), "target": String(HATCH)})

    assert_true(VehicleServer.interactive_part_list_operations(_vehicle).has(RING), "its own listed")
    for operation:StringName in [TOGGLE, &"open", &"close"]:
        assert_true(VehicleServer.interactive_part_list_operations(_vehicle).has(operation), "every vehicle's")
    VehicleServer.interactive_part_operate(_vehicle, button)
    assert_eq(_rung, [[HATCH, BUTTON]], "done to the hatch, by the button")
    assert_eq(VehicleServer.interactive_part_channel_get_levels(_vehicle), {HATCH_CHANNEL: 0.0}, "the hatch not stepped")


## A door drawn by the body's model and by a cab's: one part, gone once both let it go
func test_a_part_made_again_of_its_id_is_the_same_till_every_maker_frees_it() -> void:
    var hatch:RID = _hatch()
    var again:RID = _hatch()

    assert_eq(again, hatch, "the same part")
    VehicleServer.interactive_part_free(_vehicle, hatch)
    assert_eq(VehicleServer.interactive_part_list(_vehicle), [hatch], "kept by its other maker")
    VehicleServer.interactive_part_free(_vehicle, again)
    assert_eq(VehicleServer.interactive_part_list(_vehicle), [], "gone")


func test_a_part_opened_and_closed_sets_its_channel_so() -> void:
    _hatch()
    var opener:RID = VehicleServer.interactive_part_create(_vehicle, &"opener",
            {"operation": "open", "target": String(HATCH)})
    var closer:RID = VehicleServer.interactive_part_create(_vehicle, &"closer",
            {"operation": "close", "target": String(HATCH)})

    VehicleServer.interactive_part_operate(_vehicle, opener)
    VehicleServer.interactive_part_operate(_vehicle, opener)
    assert_eq(VehicleServer.interactive_part_channel_get_levels(_vehicle), {HATCH_CHANNEL: 1.0}, "open, and open still")
    VehicleServer.interactive_part_operate(_vehicle, closer)
    assert_eq(VehicleServer.interactive_part_channel_get_levels(_vehicle), {HATCH_CHANNEL: 0.0}, "closed")


func test_a_locked_part_is_not_operated() -> void:
    var hatch:RID = _hatch()
    VehicleServer.interactive_part_set_locked(_vehicle, hatch, true)

    VehicleServer.interactive_part_operate(_vehicle, hatch)
    assert_eq(VehicleServer.interactive_part_channel_get_levels(_vehicle), {HATCH_CHANNEL: 0.0}, "shut")


## A part its model has standing open (its control's default): its channel there from the start, so the
## first operation closes it
func test_a_part_standing_open_by_its_model_closes_on_its_first_operation() -> void:
    var lid:RID = VehicleServer.interactive_part_create(_vehicle, &"toilet_lid",
            {"source": "part.toilet_lid.position", "states": 2, "default": 1.0})
    assert_eq(VehicleServer.interactive_part_channel_get_levels(_vehicle), {&"part.toilet_lid.position": 1.0},
            "open from the start")

    VehicleServer.interactive_part_operate(_vehicle, lid)
    assert_eq(VehicleServer.interactive_part_channel_get_levels(_vehicle), {&"part.toilet_lid.position": 0.0},
            "closed by the first click")
