extends BaseCabinTool3D
class_name CabinInteractivePart

## A part of the vehicle the player operates (VehicleInteractiveParts) - a door, a hatch, a lid - as a
## control of its cab: its node turned to where the part stands now, read of the vehicle's state
## through CabinSystem (`part_positions`), by the turn this control is given for the part open
## (mesh_rotation) from where its model has it; a click on it toggles the part. The control registers
## its own handler in CabinSystem under its id (part.<part name>) while it sits in a cab, as the
## controls of no cab logic's do.

## The role every cab implementation offers it under (CabinSystem.component_list())
const ROLE:StringName = &"interactive_part"
## Its id in its cab, of the part's name
const CONTROL_ID_FORMAT:String = "part.%s"
## The vehicle's state of the parts' positions, 0 closed to 1 open (VehicleInteractiveParts)
const POSITIONS_STATE:String = "part_positions"
## The vehicle's command a part is toggled by, the part's name its parameter
const TOGGLE_COMMAND:StringName = &"part_toggle"
## The cab's action of a click on it
const TOGGLE_ACTION:StringName = &"toggle"

## The part of the vehicle it operates, by its name (VehicleInteractivePart.part_name)
@export var part_name:StringName = &"":
    set(value):
        part_name = value
        control_id = StringName(CONTROL_ID_FORMAT % part_name)
## Its node in the cab's model
@export_node_path("Node3D") var mesh_path:NodePath = "":
    set(value):
        mesh_path = value
        _mesh = null
        _dirty = true
## Its node's turn with the part open [deg], about X, Y and Z as the other controls turn theirs;
## closed, it stands as its model has it
@export var mesh_rotation:Vector3 = Vector3.ZERO

var _mesh:Node3D = null
var _mesh_basis:Basis = Basis.IDENTITY
## The cab it registered its handler in
var _registered:RID = RID()


func _enter_tree() -> void:
    _dirty = true
    if _cabin and control_id:
        CabinSystem.register_control(_cabin, control_id, _act)
        _registered = _cabin


func _exit_tree() -> void:
    super._exit_tree()
    if _registered:
        CabinSystem.unregister_control(_registered, control_id, _act)
    _registered = RID()


## The cab's action on it: a toggle moves the part on (VehicleInteractiveParts.part_toggle())
func _act(state:CabinState, action:StringName, _value:Variant) -> Variant:
    if action == TOGGLE_ACTION:
        state.send_vehicle_command(TOGGLE_COMMAND, part_name, null, target)
    return null


func _click() -> void:
    if _cabin:
        CabinSystem.act(_cabin, control_id, TOGGLE_ACTION)


func _process_dirty(_delta:float) -> void:
    if _mesh or not mesh_path:
        return
    _mesh = get_node_or_null(mesh_path) as Node3D
    if not _mesh:
        return
    _mesh_basis = _mesh.transform.basis
    _set_mouse_control(_mesh, hint_actions, _click, Callable(), Callable(), Callable(), Vector3.ZERO, Vector3.ZERO)


## Its node turned to where the part stands
func _process_tool(_delta:float) -> void:
    if not is_instance_valid(_mesh) or not _vehicle_rid:
        return
    var opened:float = float(Dictionary(_vehicle_state_value(POSITIONS_STATE, {})).get(part_name, 0.0))
    var turn:Vector3 = mesh_rotation * opened
    _mesh.transform.basis = _mesh_basis * Basis(Vector3.RIGHT, deg_to_rad(turn.x)) \
            * Basis(Vector3.UP, deg_to_rad(turn.y)) * Basis(Vector3.FORWARD, deg_to_rad(turn.z))
