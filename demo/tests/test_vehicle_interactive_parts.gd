extends GutTest

## A vehicle's interactive parts (VehicleInteractiveParts): each operated by the vehicle's commands, moved from
## position to position over its operating time and set to the vehicle's channel as it moves - the
## position announced by VehicleServer.part_position_changed, nothing done for a part standing still

const HOOD:StringName = &"hood.front.left"
const SHUTTER:StringName = &"shutter.0"
## The hood's time from closed to open [s], ticked in halves of it
const OPERATING_TIME:float = 2.0
const HALF_TIME:float = 1.0
## The shutter's positions: closed, half open, open
const SHUTTER_STATES:int = 3

var _vehicle:RID = RID()
var _controller:RID = RID()


func before_each() -> void:
    var hood:VehicleInteractivePart = VehicleInteractivePart.new()
    hood.part_name = HOOD
    hood.caption = "Engine hood"
    hood.operating_time = OPERATING_TIME
    var shutter:VehicleInteractivePart = VehicleInteractivePart.new()
    shutter.part_name = SHUTTER
    shutter.states = SHUTTER_STATES
    shutter.operating_time = 0.0
    var parts:VehicleInteractiveParts = VehicleInteractiveParts.new()
    var described:Array[VehicleInteractivePart] = [hood, shutter]
    parts.parts = described
    var description:RoadVehicleController = RoadVehicleController.new()
    description.add_component(parts)
    _vehicle = VehicleServer.vehicle_create()
    _controller = VehicleServer.controller_create()
    RoadVehicleServer.vehicle_attach(_vehicle)
    VehicleServer.controller_configure(_controller, description)
    VehicleServer.vehicle_bind_controller(_vehicle, _controller)


func after_each() -> void:
    VehicleServer.vehicle_free(_vehicle)
    VehicleServer.controller_free(_controller)


## One tick of the vehicle's components
func _tick(seconds:float) -> void:
    (VehicleServer.vehicle_get_controller(_vehicle) as VehicleController).process_components(seconds)


func test_a_part_toggled_opens_over_its_operating_time_and_closes_again() -> void:
    watch_signals(VehicleServer)

    VehicleServer.vehicle_send_command(_vehicle, "part_toggle", HOOD)
    _tick(HALF_TIME)
    assert_signal_emitted_with_parameters(VehicleServer, "part_position_changed", [_vehicle, HOOD, 0.5])
    _tick(HALF_TIME)
    assert_eq(VehicleServer.part_get_positions(_vehicle), {HOOD: 1.0}, "open after its operating time")

    VehicleServer.vehicle_send_command(_vehicle, "part_toggle", HOOD)
    _tick(OPERATING_TIME)
    assert_eq(VehicleServer.part_get_positions(_vehicle), {HOOD: 0.0}, "closed again")


func test_a_part_standing_still_is_not_moved_nor_announced() -> void:
    VehicleServer.vehicle_send_command(_vehicle, "part_set", HOOD, 1.0)
    _tick(OPERATING_TIME)
    watch_signals(VehicleServer)

    _tick(OPERATING_TIME)

    assert_signal_not_emitted(VehicleServer, "part_position_changed")


func test_a_part_of_three_states_steps_through_them_and_back_to_the_first() -> void:
    var positions:Array[float] = []
    for step:int in SHUTTER_STATES + 1:
        VehicleServer.vehicle_send_command(_vehicle, "part_toggle", SHUTTER)
        _tick(HALF_TIME)
        positions.append(VehicleServer.part_get_positions(_vehicle)[SHUTTER])

    assert_eq(positions, [0.5, 1.0, 0.0, 0.5] as Array[float], "of no operating time it stands there at once")


func test_the_positions_are_in_the_vehicle_state_and_named_as_the_model_format_names_them() -> void:
    VehicleServer.vehicle_send_command(_vehicle, "part_set", HOOD, 1.0)
    _tick(OPERATING_TIME)

    assert_eq(VehicleServer.vehicle_dump_state(_vehicle).get("part_positions"), {HOOD: 1.0, SHUTTER: 0.0})
    assert_eq(VehicleServer.part_get_channel(HOOD), &"part.hood.front.left.position")


## The vehicle's models posed by a part's position as it is announced, without a frame
func test_the_model_is_posed_by_the_part_as_it_moves() -> void:
    var drawn:RID = VehicleServer.vehicle_create()
    VehicleServer.part_set_position(drawn, HOOD, 1.0)
    var node:Node3D = Node3D.new()
    add_child_autofree(node)
    var appearance:VehicleAppearance = VehicleAppearance.new()
    appearance.data_path = "res://tests/fixtures"
    appearance.model_filename = "scene_model_lights.tscn"
    appearance.rendering_backend = &"scene"
    RailVehicleRenderingServer.vehicle_attach(drawn, node.get_instance_id())
    RailVehicleRenderingServer.vehicle_set_editable(drawn, true)
    RailVehicleRenderingServer.vehicle_set_appearance(drawn, appearance)
    RailVehicleRenderingServer.vehicle_set_transform(drawn, Transform3D())
    var channel:StringName = VehicleServer.part_get_channel(HOOD)

    assert_eq(RailVehicleRenderingServer.vehicle_get_channels(drawn).get(channel), 1.0,
            "a model built takes the positions set before")
    VehicleServer.part_set_position(drawn, HOOD, 0.0)
    assert_eq(RailVehicleRenderingServer.vehicle_get_channels(drawn).get(channel), 0.0,
            "the change drawn as it is announced")
    RailVehicleRenderingServer.vehicle_detach(drawn)
    VehicleServer.vehicle_free(drawn)


## A part's configuration changed on the vehicle running: taken at once, where it stands kept, the
## vehicle's configuration announced changed
func test_a_parts_configuration_changed_is_taken_at_once_its_position_kept() -> void:
    VehicleServer.vehicle_send_command(_vehicle, "part_set", HOOD, 1.0)
    _tick(OPERATING_TIME)
    var parts:VehicleInteractiveParts = VehicleServer.vehicle_component_get(_vehicle,
            VehicleComponentType.COMPONENT_PARTS)
    watch_signals(VehicleServer)

    (parts.parts[0] as VehicleInteractivePart).operating_time = HALF_TIME

    assert_signal_emitted(VehicleServer, "vehicle_config_changed")
    assert_eq(parts.part_get_position(HOOD), 1.0, "open still")
    VehicleServer.vehicle_send_command(_vehicle, "part_toggle", HOOD)
    _tick(HALF_TIME)
    assert_eq(parts.part_get_position(HOOD), 0.0, "closed in its new time")
    assert_eq(VehicleServer.vehicle_dump_config(_vehicle)["interactive_parts"][0]["operating_time"], HALF_TIME)
