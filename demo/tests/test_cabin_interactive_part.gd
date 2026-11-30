extends GutTest

## A part of the vehicle the player operates (VehicleInteractiveParts) as a control of its cab
## (CabinInteractivePart): a click on it toggles the part, its node turned to where the part stands

const IMPLEMENTATION:StringName = &"test_cabin_interactive_part"
const HOOD:StringName = &"hood.interior"
## The hood's turn open [deg] about Y
const OPEN_TURN:Vector3 = Vector3(0.0, 90.0, 0.0)
## A tick long enough for the hood of no operating time
const TICK:float = 0.1


class TestCabinImplementation extends CabinImplementation:
    func _component_list() -> Array[CabinComponentInfo]:
        return []

    func _component_create(_name:StringName) -> Node3D:
        return null


var _vehicle:RID = RID()
var _controller:RID = RID()
var _cabin:RID = RID()
var _cab:Cabin3D = null
var _control:CabinInteractivePart = null
var _node:MeshInstance3D = null


func before_each() -> void:
    CabinSystem.implementation_register(IMPLEMENTATION, TestCabinImplementation.new())
    var hood:VehicleInteractivePart = VehicleInteractivePart.new()
    hood.part_name = HOOD
    hood.operating_time = 0.0
    var parts:VehicleInteractiveParts = VehicleInteractiveParts.new()
    var described:Array[VehicleInteractivePart] = [hood]
    parts.parts = described
    var description:RoadVehicleController = RoadVehicleController.new()
    description.add_component(parts)
    _vehicle = VehicleServer.vehicle_create()
    _controller = VehicleServer.controller_create()
    RoadVehicleServer.vehicle_attach(_vehicle)
    VehicleServer.controller_configure(_controller, description)
    VehicleServer.vehicle_bind_controller(_vehicle, _controller)
    _cabin = VehicleServer.cabin_create()
    VehicleServer.vehicle_cabin_attach(_vehicle, _cabin)
    _cab = Cabin3D.new()
    _cab.set_cabin(_cabin)
    _node = MeshInstance3D.new()
    _node.name = "Hood"
    _node.mesh = BoxMesh.new()
    _cab.add_child(_node)
    _control = CabinSystem.component_create(IMPLEMENTATION, CabinInteractivePart.ROLE) as CabinInteractivePart
    _control.part_name = HOOD
    _control.mesh_rotation = OPEN_TURN
    _cab.add_child(_control)
    _control.mesh_path = _control.get_path_to(_node)
    add_child_autofree(_cab)
    _control.set_vehicle_rid(_vehicle)


func after_each() -> void:
    CabinSystem.implementation_unregister(IMPLEMENTATION)
    VehicleServer.vehicle_free(_vehicle)
    VehicleServer.controller_free(_controller)
    VehicleServer.cabin_free(_cabin)


func _tick() -> void:
    (VehicleServer.vehicle_get_controller(_vehicle) as VehicleController).process_components(TICK)


func test_a_click_on_it_toggles_the_part() -> void:
    assert_eq(_control.control_id, StringName(CabinInteractivePart.CONTROL_ID_FORMAT % HOOD), "its id of the part")

    CabinSystem.act(_cabin, _control.control_id, CabinInteractivePart.TOGGLE_ACTION)
    _tick()

    assert_eq(VehicleServer.part_get_positions(_vehicle).get(HOOD), 1.0, "opened")


func test_its_node_turns_to_where_the_part_stands() -> void:
    var closed:Basis = _node.transform.basis
    VehicleServer.vehicle_send_command(_vehicle, "part_set", HOOD, 1.0)
    _tick()

    await wait_process_frames(2)

    assert_true(_node.transform.basis.is_equal_approx(closed * Basis(Vector3.UP, deg_to_rad(OPEN_TURN.y))),
            "turned by its turn open")


func test_out_of_its_cab_it_operates_nothing() -> void:
    var id:StringName = _control.control_id
    _cab.remove_child(_control)

    assert_false(CabinSystem.has_control(_cabin, id), "its handler let go of")
    _control.free()
