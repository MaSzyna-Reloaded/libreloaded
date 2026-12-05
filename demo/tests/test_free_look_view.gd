extends ReloadedGutTest

## FreeLookView's zoom, on the project's actions: camera_zoom_in/out (Ctrl and the wheel) change the
## field of view a step at a time, camera_zoom_hold (the middle button) holds hold_zoom_fov while
## down and lets go of it back to what the field of view was. The zoom is consumed; the plain wheel
## is left alone, for a game's binding of it (the main controller).

const HOLD_FOV:float = 20.0

## Stands for Player's own _unhandled_input (CabinLogic.input()): what the zoom leaves alone
## reaches it, what it takes does not
class _UnhandledInputProbe extends Node:
    var received:int = 0
    func _unhandled_input(event:InputEvent) -> void:
        if event is InputEventMouseButton and event.pressed:
            received += 1

var _view:FreeLookView
var _probe:_UnhandledInputProbe


func before_each() -> void:
    _view = FreeLookView.new()
    add_child(_view)
    _probe = _UnhandledInputProbe.new()
    add_child(_probe)


func after_each() -> void:
    _view.free()
    _probe.free()


func _mouse(p_button:MouseButton, p_pressed:bool, p_ctrl:bool) -> void:
    var event:InputEventMouseButton = InputEventMouseButton.new()
    event.button_index = p_button
    event.pressed = p_pressed
    event.ctrl_pressed = p_ctrl
    Input.parse_input_event(event)
    await wait_idle_frames(1)


func test_ctrl_and_the_wheel_change_the_field_of_view() -> void:
    var fov:float = _view.fov

    await _mouse(MOUSE_BUTTON_WHEEL_UP, true, true)
    assert_lt(_view.fov, fov, "Ctrl and the wheel up narrow it")

    await _mouse(MOUSE_BUTTON_WHEEL_DOWN, true, true)
    await _mouse(MOUSE_BUTTON_WHEEL_DOWN, true, true)
    assert_gt(_view.fov, fov, "Ctrl and the wheel down widen it")


func test_the_zoom_never_reaches_a_cab_control_too() -> void:
    await _mouse(MOUSE_BUTTON_WHEEL_UP, true, true)

    assert_eq(_probe.received, 0, "the zoom took it")


func test_the_plain_wheel_is_left_for_another_binding() -> void:
    var fov:float = _view.fov

    await _mouse(MOUSE_BUTTON_WHEEL_UP, true, false)
    await _mouse(MOUSE_BUTTON_WHEEL_DOWN, true, false)

    assert_eq(_view.fov, fov, "the plain wheel does not zoom")
    assert_eq(_probe.received, 2, "it reaches the cab's controls")


func test_the_held_zoom_jumps_to_its_field_of_view_and_back() -> void:
    _view.hold_zoom_fov = HOLD_FOV
    var fov:float = _view.fov

    await _mouse(MOUSE_BUTTON_MIDDLE, true, false)
    assert_eq(_view.fov, HOLD_FOV, "held, it jumps to the held zoom's field of view")
    assert_eq(_probe.received, 0, "the held zoom took it")

    await _mouse(MOUSE_BUTTON_MIDDLE, false, false)
    assert_eq(_view.fov, fov, "let go, it is back to what it was")


func test_no_held_zoom_set_leaves_the_middle_button_alone() -> void:
    var fov:float = _view.fov

    await _mouse(MOUSE_BUTTON_MIDDLE, true, false)
    await _mouse(MOUSE_BUTTON_MIDDLE, false, false)

    assert_eq(_view.fov, fov, "no held zoom set, the middle button does nothing")
    assert_eq(_probe.received, 1, "it reaches the cab's controls")
