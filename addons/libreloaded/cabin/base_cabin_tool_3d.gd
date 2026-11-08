extends Node3D
class_name BaseCabinTool3D

## A cabin element knows which vehicle it sits in and nothing else about it: every read and every
## manipulation goes through CabinSystem, which holds the vehicle's handle and is the only place
## that talks to the vehicle servers. There is deliberately no path to a controller here - the
## cabin root is told which vehicle it belongs to and passes that down.

var _vehicle_rid:RID
## The cabin of the Cabin3D this element sits in, taken when it enters the tree - a cab is rebuilt
## for another cabin
var _cabin:RID
var _dirty:bool = false
## The element's time - the simulation's
var _clock:SimulationClock = SimulationClock.new()
## This control as CabinHUDMouseSystem knows it, once its mesh is found
var _mouse_control:RID = RID()
## What _set_mouse_control() was last given - its caption is made again from it
## (update_mouse_hints())
var _mouse_setup:Array = []
## What the control shows now under its caption (_set_mouse_state()), shown again with a new caption
var _mouse_state_shown:String = ""

## The group of every control with a caption: a game calls update_mouse_hints() on it when the
## names of the keys change (another binding, another device)
const MOUSE_HINTS_GROUP:StringName = &"cabin_mouse_hints"
## Names the keys of an action under a control's caption, `(action:String) -> PackedStringArray`:
## a game that binds its input outside the InputMap (a pad's combinations), or shows the device in
## use, sets its own. Unset, the InputMap's events as InputEventNames names them (input_map_hints())
static var action_hints:Callable = Callable()
## Between the names of a control's keys under its caption (CabinControlTooltip splits them by it)
const HINTS_SEPARATOR:String = " / "

signal vehicle_rid_changed
## Emitted while the previous vehicle is still the one connected, for disconnecting from it.
signal vehicle_rid_changing

## Cabin control id (the cab data's label) - manipulations are reported to CabinSystem under this
## id; the registered cabin logic decides what they do to the vehicle.
@export var control_id:StringName = &""
## What the control is called, shown when the mouse is over it - set by whoever builds the cab
@export var caption:String = ""
## Which way an increase goes when the control is dragged with the mouse, per mouse axis (x: +1
## right, y: +1 down). Zero, the default, follows the control's grip on screen; the MMD catalog
## sets it for a control where that does not work.
@export var mouse_drag_signs:Vector2 = Vector2.ZERO
## The vehicle of the cab this element reads - the one it is in, the one its controls drive, or the
## pantographs' (MmdSemanticCatalog's `target`)
@export var target:CabinState.Target = CabinState.Target.OCCUPIED
## The keys of this control, named under its caption - the cab logic takes them (CabinLogic.input())
@export var hint_actions:PackedStringArray = []
## Turn the mesh about its own axes as its parent sees them, its scale kept: a mesh scaled unevenly
## (an EU07's wiper handle, 3.2 x 5.2 x 9.9) shears when turned in its own frame, as the original's
## gauges turn - a game's own controls (a patch's) turn as a real one does
@export var turn_unscaled:bool = false
## The mesh's rotation at each whole position from the first, between them in proportion - a switch
## whose positions do not follow one turn (a ČD 181's wiper switch: 0 up, 1 left, 2 right); none,
## the control's own offset and step
@export var position_rotations:PackedVector3Array = []:
    set(x):
        position_rotations = x
        _dirty = true
## The axis the mesh turns about, in its own frame, by the turn about its up (position_rotations' y):
## ZERO, its own axes - a knob on a slanted stem turns about none of them
@export var turn_axis:Vector3 = Vector3.ZERO
## The point the mesh turns about, in its own frame: ZERO, its origin - a mesh made where its origin
## lies off it (a cab model's knob built at the cab floor's origin) turns about its own middle
@export var turn_pivot:Vector3 = Vector3.ZERO:
    set(x):
        turn_pivot = x
        _dirty = true
## A wiper animation (MMD `wip`): the control's first submodel below it and that one's first turn
## with it, by the same angle (TGauge gt_Wiper, Gauge.cpp:469-479) - wipers, folding doors, the
## alarm chain's handle
@export var wiper_chain:bool = false

## How deep the wiper animation turns the submodels below the control (Gauge.cpp:472-478)
const WIPER_CHAIN_DEPTH:int = 2
## A step of at least this share of the friction sets an element at its target outright
## (TGauge::Update(), Gauge.cpp:366)
const FRICTION_SNAP_SHARE:float = 0.5
var _wiper_chain_meshes:Array[Node3D] = []
var _wiper_chain_bases:Array[Basis] = []


## The submodels a wiper animation turns with `mesh`, taken once its mesh is found
func _take_wiper_chain(mesh:Node3D) -> void:
    _wiper_chain_meshes.clear()
    _wiper_chain_bases.clear()
    if not wiper_chain:
        return
    var node:Node3D = mesh
    for _depth:int in range(WIPER_CHAIN_DEPTH):
        var children:Array[Node] = node.get_children().filter(func(child:Node) -> bool: return child is Node3D)
        if not children:
            return
        node = children[0]
        _wiper_chain_meshes.append(node)
        _wiper_chain_bases.append(node.basis)


## The wiper chain turned by `rotation`, the control's own turn
func _pose_wiper_chain(rotation:Basis) -> void:
    for index:int in range(_wiper_chain_meshes.size()):
        _wiper_chain_meshes[index].basis = _wiper_chain_bases[index] * rotation


## The vehicle this element sits in, as the cabin root hands it down.
func set_vehicle_rid(vehicle_rid:RID) -> void:
    if _vehicle_rid == vehicle_rid:
        return
    vehicle_rid_changing.emit()
    _vehicle_rid = vehicle_rid
    _dirty = true
    if _vehicle_rid:
        vehicle_rid_changed.emit()


func get_vehicle_rid() -> RID:
    return _vehicle_rid


## The cabin of the Cabin3D `node` sits in, RID() outside one
static func cabin_of(node:Node) -> RID:
    var ancestor:Node = node.get_parent()
    while ancestor and not ancestor is Cabin3D:
        ancestor = ancestor.get_parent()
    return (ancestor as Cabin3D).get_cabin() if ancestor else RID()


## One named value of the vehicle's state - what a control reads, being driven by a property name
## out of the MMD. The dump behind it is built once a frame for the whole cab.
func _vehicle_state_value(key:String, default_value:Variant = null) -> Variant:
    return CabinSystem.vehicle_state_value(CabinState.vehicle_of(_vehicle_rid, target), key, default_value)


## The whole of it, for the few places that genuinely read several unrelated values at once.
func _vehicle_state() -> Dictionary:
    return CabinSystem.vehicle_state(_vehicle_rid)


func _vehicle_config() -> Dictionary:
    return CabinSystem.vehicle_config(_vehicle_rid)


## The driver's hand on this control - a click, a drag by one position: the cab logic decides what it
## does, the same as for its key (CabinLogic.press()). The widget only shows what follows.
func press() -> void:
    if _cab_logic():
        _cab_logic().press(control_id)


func release() -> void:
    if _cab_logic():
        _cab_logic().release(control_id)


func increase() -> void:
    if _cab_logic():
        _cab_logic().increase(control_id)


func decrease() -> void:
    if _cab_logic():
        _cab_logic().decrease(control_id)


## The logic of the cab this control is in, when it has one and the control reports
func _cab_logic() -> CabinLogic:
    return CabinSystem.vehicle_get_cab_logic(_vehicle_rid) if _vehicle_rid and control_id else null


# _notification runs on every class of the hierarchy, unlike _ready/_enter_tree overridden below.
func _notification(what:int) -> void:
    if what == NOTIFICATION_ENTER_TREE:
        _cabin = cabin_of(self)
        CabinSystem.control_changed.connect(_on_cabin_control_changed)
    elif what == NOTIFICATION_EXIT_TREE:
        CabinSystem.control_changed.disconnect(_on_cabin_control_changed)
        if _mouse_control.is_valid():
            CabinHUDMouseSystem.control_free(_mouse_control)
            _mouse_control = RID()


## Shows a control value set in CabinSystem (e.g. from the console) without reporting it back.
func _on_cabin_control_changed(cabin:RID, p_control_id:StringName, value:Variant) -> void:
    if not p_control_id == control_id or not _cabin or not cabin == _cabin:
        return
    _apply_control_value(value)


func _apply_control_value(_value:Variant) -> void:
    pass


## Sets `mesh` turned by `rotation` (degrees, X, Y, Z as the widgets animate) and moved by `offset`
## from where it was made (`original_basis`, `original_position`), its turn_pivot standing still
func _place_mesh(mesh:Node3D, original_basis:Basis, original_position:Vector3, rotation:Vector3, offset:Vector3) -> void:
    var turned:Basis = original_basis
    if not turn_axis == Vector3.ZERO:
        turned = Basis((original_basis * turn_axis).normalized(), deg_to_rad(rotation.y)) * turned
    elif turn_unscaled:
        # about its own axes as its parent sees them: a mesh of uneven scale turns, not shears
        turned = Basis((original_basis * Vector3.FORWARD).normalized(), deg_to_rad(rotation.z)) * turned
        turned = Basis((original_basis * Vector3.UP).normalized(), deg_to_rad(rotation.y)) * turned
        turned = Basis((original_basis * Vector3.RIGHT).normalized(), deg_to_rad(rotation.x)) * turned
    else:
        turned = turned * Basis(Vector3.RIGHT, deg_to_rad(rotation.x)) * Basis(Vector3.UP, deg_to_rad(rotation.y)) \
                * Basis(Vector3.FORWARD, deg_to_rad(rotation.z))
    mesh.transform.basis = turned
    # the offset along its own axes, as its rest turns them (#57)
    mesh.position = original_position + original_basis * (offset + turn_pivot) - turned * turn_pivot


## The rotation at `at` positions from the first, of position_rotations
func _position_rotation(at:float) -> Vector3:
    at = clampf(at, 0.0, position_rotations.size() - 1)
    var below:int = floori(at)
    var above:int = mini(below + 1, position_rotations.size() - 1)
    return position_rotations[below].lerp(position_rotations[above], at - below)


## Makes `mesh` operable by mouse with this control's own operations; an empty `increase` leaves
## it click-only. `actions` are the keys that do the same, shown next to the caption
## (drivermode.cpp:373). `step_rotation` (degrees, applied X, Y, Z as the widgets animate) and
## `step_position` are how far one increase moves the mesh, so a drag follows the grip;
## `step_position` goes along `rest_basis`, the mesh's basis before the control moved it. A valid
## `drag` takes the drag's travel in pixels in place of the increase/decrease steps.
func _set_mouse_control(mesh:Node3D, actions:PackedStringArray, pressed:Callable, released:Callable,
        increase:Callable, decrease:Callable, step_rotation:Vector3, step_position:Vector3,
        drag:Callable = Callable(), rest_basis:Basis = Basis.IDENTITY) -> void:
    if _mouse_control.is_valid():
        CabinHUDMouseSystem.control_free(_mouse_control)
    _mouse_setup = [mesh, actions, pressed, released, increase, decrease, step_rotation,
            step_position, drag, rest_basis]
    add_to_group(MOUSE_HINTS_GROUP)
    var names_of:Callable = action_hints if action_hints.is_valid() else input_map_hints
    var hints:PackedStringArray = []
    for action_name:String in actions:
        if action_name:
            hints.append_array(names_of.call(action_name))
    var step_basis:Basis = Basis(Vector3.RIGHT, deg_to_rad(step_rotation.x)) \
            * Basis(Vector3.UP, deg_to_rad(step_rotation.y)) \
            * Basis(Vector3.FORWARD, deg_to_rad(step_rotation.z))
    _mouse_control = CabinHUDMouseSystem.control_create(mesh.get_instance_id(),
            caption, HINTS_SEPARATOR.join(hints), pressed, released, increase, decrease,
            step_basis, step_position, drag, mouse_drag_signs, rest_basis)


## The caption made again with the keys' names as they are now (action_hints) - after the player
## bound another key, or took up another device
func update_mouse_hints() -> void:
    if _mouse_control.is_valid() and _mouse_setup and is_instance_valid(_mouse_setup[0]):
        _set_mouse_control.callv(_mouse_setup)
        _set_mouse_state(_mouse_state_shown)


## The keys of `action_name` on the InputMap, as InputEventNames names them
static func input_map_hints(action_name:String) -> PackedStringArray:
    var hints:PackedStringArray = []
    if InputMap.has_action(action_name):
        for event:InputEvent in InputMap.action_get_events(action_name):
            hints.append(InputEventNames.event_name(event))
    return hints


## A two-state control's state under its caption - msgids the tooltip's Label translates, from the
## wrapper's own catalogue (addons/libreloaded/translations)
const STATE_ON:String = "on"
const STATE_OFF:String = "off"


## What the control shows now, for the caption under the cursor (CabinHUDMouseSystem).
func _set_mouse_state(state:String) -> void:
    _mouse_state_shown = state
    if _mouse_control.is_valid():
        CabinHUDMouseSystem.control_set_state(_mouse_control, state)


func _exit_tree() -> void:
    set_vehicle_rid(RID())
    _dirty = true


## How far an element moves towards its target in a step of `delta` seconds at `animation_speed`
## (1 / the MMD friction): TGauge::Update() (Gauge.cpp:364-376) - no friction, or a step of half of
## it or more, sets it outright ("zabezpieczenie przed oscylacjami dla dlugich czasow"), so a slow
## frame or a fast simulation never throws it past the target into a spin
static func friction_weight(delta:float, animation_speed:float) -> float:
    var weight:float = delta * animation_speed
    if animation_speed <= 0.0 or weight >= FRICTION_SNAP_SHARE:
        return 1.0
    return weight


func _process_dirty(delta):
    pass


func _process_tool(delta):
    pass


func _process(delta):
    var seconds:float = _clock.advance(delta)
    if _dirty:
        _dirty = false
        _process_dirty(seconds)
    _process_tool(seconds)
