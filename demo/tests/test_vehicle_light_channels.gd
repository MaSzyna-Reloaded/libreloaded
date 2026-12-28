extends ReloadedGutTest

## VehicleServer's light channels: the level each light of a vehicle shines at, set by whoever decides
## it and announced as it changes - and the vehicle's model lit by them at once, nothing read per frame

const DATA_PATH:String = "res://tests/fixtures"
## A model of a spot light on the front left headlight's channel
const MODEL:String = "scene_model_lights.tscn"
const HEADLIGHT:StringName = &"headlight.front.left.level"
const EXHAUST:StringName = &"engine.exhaust.0.output"
const LIT:float = 1.0
const DARK:float = 0.0

var _vehicle:RID = RID()


func after_each() -> void:
    if _vehicle.is_valid():
        RailVehicleRenderingServer.vehicle_detach(_vehicle)
        VehicleServer.vehicle_free(_vehicle)
    _vehicle = RID()


func test_a_level_set_is_announced_once_and_read_back() -> void:
    _vehicle = VehicleServer.vehicle_create()
    watch_signals(VehicleServer)

    VehicleServer.light_channel_set_level(_vehicle, HEADLIGHT, LIT)
    VehicleServer.light_channel_set_level(_vehicle, HEADLIGHT, LIT)

    assert_signal_emit_count(VehicleServer, "light_channel_level_changed", 1, "the same level again is no change")
    assert_signal_emitted_with_parameters(VehicleServer, "light_channel_level_changed", [_vehicle, HEADLIGHT, LIT])
    assert_eq(VehicleServer.light_channel_get_levels(_vehicle), {HEADLIGHT: LIT})


func test_the_channels_are_named_as_the_model_format_names_them() -> void:
    assert_eq(RailVehicleServer.lamp_get_channel(RailVehicleLighting.LIGHT_END_FRONT,
            RailVehicleLighting.LIGHT_TYPE_HEADLIGHT_LEFT), HEADLIGHT)
    assert_eq(RailVehicleServer.lamp_get_channel(RailVehicleLighting.LIGHT_END_REAR,
            RailVehicleLighting.LIGHT_TYPE_REDMARKER_RIGHT), &"redmarker.rear.right.level")
    assert_eq(RailVehicleServer.lamp_get_channel(RailVehicleLighting.LIGHT_END_FRONT,
            RailVehicleLighting.LIGHT_TYPE_HIGH_BEAM_LEFT), &"highbeam.front.left.level")
    assert_eq(RailVehicleServer.lamp_get_channel(RailVehicleLighting.LIGHT_END_REAR,
            RailVehicleLighting.LIGHT_TYPE_HIGH_BEAM_RIGHT), &"highbeam.rear.right.level")
    assert_eq(RailVehicleServer.interior_light_get_channel(), &"interior.level")
    assert_eq(RailVehicleServer.exhaust_get_channel(0), EXHAUST)
    assert_eq(RailVehicleServer.cab_light_get_channel(RailVehicleCabinKind.RAIL_VEHICLE_CABIN_REAR),
            &"cab.rear.level")
    assert_eq(RailVehicleServer.cab_light_get_channel(RailVehicleCabinKind.RAIL_VEHICLE_CABIN_MACHINE),
            &"", "a cab of no end has no channel")


func test_the_model_is_lit_as_the_level_changes_without_a_frame() -> void:
    _vehicle = VehicleServer.vehicle_create()
    VehicleServer.light_channel_set_level(_vehicle, HEADLIGHT, LIT)
    var node:Node3D = Node3D.new()
    add_child_autofree(node)
    var appearance:VehicleAppearance = VehicleAppearance.new()
    appearance.data_path = DATA_PATH
    appearance.model_filename = MODEL
    appearance.rendering_backend = &"scene"
    RailVehicleRenderingServer.vehicle_attach(_vehicle, node.get_instance_id())
    RailVehicleRenderingServer.vehicle_set_editable(_vehicle, true)
    RailVehicleRenderingServer.vehicle_set_appearance(_vehicle, appearance)
    RailVehicleRenderingServer.vehicle_set_transform(_vehicle, Transform3D())

    assert_eq(RailVehicleRenderingServer.vehicle_get_channels(_vehicle).get(HEADLIGHT), LIT,
            "a model built takes the levels set before")
    VehicleServer.light_channel_set_level(_vehicle, HEADLIGHT, DARK)
    assert_eq(RailVehicleRenderingServer.vehicle_get_channels(_vehicle).get(HEADLIGHT), DARK,
            "the change drawn as it is announced")


## An emitter's channel set by whoever decides it (the engine's exhaust), announced once and drawn by
## the vehicle's models as a light's is
func test_an_emitter_channel_is_announced_and_drawn() -> void:
    _vehicle = VehicleServer.vehicle_create()
    watch_signals(VehicleServer)

    VehicleServer.emitter_channel_set_level(_vehicle, EXHAUST, LIT)
    VehicleServer.emitter_channel_set_level(_vehicle, EXHAUST, LIT)

    assert_signal_emit_count(VehicleServer, "emitter_channel_level_changed", 1)
    assert_eq(VehicleServer.emitter_channel_get_levels(_vehicle), {EXHAUST: LIT})
    assert_eq(VehicleServer.light_channel_get_levels(_vehicle), {}, "no light of it")
