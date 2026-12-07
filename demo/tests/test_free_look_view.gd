extends ReloadedGutTest

## FreeLookView's zoom, on the project's actions: camera_zoom_in/out (Ctrl and the wheel) zoom in
## and out a step at a time, camera_zoom_hold (the middle button) zooms in while down (hold_zoom)
## and lets go of it back to what the field of view was - the step and the held zoom project
## settings, each eased to, smoothly, and no more once there. While the right button looks around,
## the zoom's button needs no modifier, and the mouse turns the view - each axis the other way where
## its setting inverts it. The zoom
## is consumed; the plain wheel is left alone, for a game's binding of it (the main controller).

## The held zoom set in the tests, not its default [times]
const HOLD_ZOOM:float = 3.0
## The zoom's step set in the tests, not its default [%]
const ZOOM_STEP:float = 20.0
## The field of view a notch of the zoom divides or multiplies
const NOTCH:float = 1.0 + ZOOM_STEP / FreeLookView.PERCENT
## Long enough for any zoom to ease to where it goes [s]
const SETTLE_SECONDS:float = 1.0
## The mouse's motion a frame while looking around [px], and for how many frames
const LOOK_MOTION:Vector2 = Vector2(10.0, 10.0)
const LOOK_FRAMES:int = 10

## Stands for Player's own _unhandled_input (CabinLogic.input()): what the zoom leaves alone
## reaches it, what it takes does not
class _UnhandledInputProbe extends Node:
    var received:int = 0
    func _unhandled_input(event:InputEvent) -> void:
        if event is InputEventMouseButton and event.pressed and event.button_index != MOUSE_BUTTON_RIGHT:
            received += 1

var _view:FreeLookView
var _probe:_UnhandledInputProbe


var _zoom_step:Variant = null
var _hold_zoom:Variant = null


func before_all() -> void:
    _zoom_step = ProjectSettings.get_setting(FreeLookView.ZOOM_STEP_SETTING)
    _hold_zoom = ProjectSettings.get_setting(FreeLookView.HOLD_ZOOM_SETTING)
    ProjectSettings.set_setting(FreeLookView.ZOOM_STEP_SETTING, ZOOM_STEP)
    ProjectSettings.set_setting(FreeLookView.HOLD_ZOOM_SETTING, HOLD_ZOOM)


func after_all() -> void:
    ProjectSettings.set_setting(FreeLookView.ZOOM_STEP_SETTING, _zoom_step)
    ProjectSettings.set_setting(FreeLookView.HOLD_ZOOM_SETTING, _hold_zoom)


func before_each() -> void:
    _view = FreeLookView.new()
    add_child(_view)
    _probe = _UnhandledInputProbe.new()
    add_child(_probe)


func after_each() -> void:
    _view.free()
    _probe.free()
    Input.set_mouse_mode(Input.MOUSE_MODE_VISIBLE)


## Looks around: the right button held, the mouse moved by `p_motion` a frame, let go once the look
## has settled
func _look(p_motion:Vector2) -> void:
    await _mouse(MOUSE_BUTTON_RIGHT, true, false)
    for _frame:int in LOOK_FRAMES:
        var event:InputEventMouseMotion = InputEventMouseMotion.new()
        event.relative = p_motion
        Input.parse_input_event(event)
        await wait_idle_frames(1)
    await _mouse(MOUSE_BUTTON_RIGHT, false, false)
    await wait_seconds(SETTLE_SECONDS)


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
    await wait_seconds(SETTLE_SECONDS)
    assert_almost_eq(_view.fov, fov / NOTCH, 0.001, "Ctrl and the wheel up zoom in")

    await _mouse(MOUSE_BUTTON_WHEEL_DOWN, true, true)
    await _mouse(MOUSE_BUTTON_WHEEL_DOWN, true, true)
    await wait_seconds(SETTLE_SECONDS)
    assert_almost_eq(_view.fov, fov * NOTCH, 0.001, "Ctrl and the wheel down zoom out")


func test_the_zoom_eases_the_field_of_view_and_stops_once_there() -> void:
    _view.hold_zoom = true
    var fov:float = _view.fov
    watch_signals(_view)

    await _mouse(MOUSE_BUTTON_MIDDLE, true, false)
    await wait_idle_frames(2)
    assert_lt(_view.fov, fov, "on its way")
    assert_gt(_view.fov, fov / HOLD_ZOOM, "not there at once")

    await wait_seconds(SETTLE_SECONDS)
    assert_almost_eq(_view.fov, fov / HOLD_ZOOM, 0.001, "there")
    var count:int = get_signal_emit_count(_view, "fov_changed")
    await wait_idle_frames(5)
    assert_signal_emit_count(_view, "fov_changed", count, "once there, it is eased no more")


func test_the_step_follows_its_setting() -> void:
    var fov:float = _view.fov
    ProjectSettings.set_setting(FreeLookView.ZOOM_STEP_SETTING, 2.0 * ZOOM_STEP)

    await _mouse(MOUSE_BUTTON_WHEEL_UP, true, true)
    await wait_seconds(SETTLE_SECONDS)
    ProjectSettings.set_setting(FreeLookView.ZOOM_STEP_SETTING, ZOOM_STEP)

    assert_almost_eq(_view.fov, fov / (1.0 + 2.0 * ZOOM_STEP / FreeLookView.PERCENT), 0.001,
            "a notch zooms in by the step set")


func test_the_zoom_never_reaches_a_cab_control_too() -> void:
    await _mouse(MOUSE_BUTTON_WHEEL_UP, true, true)

    assert_eq(_probe.received, 0, "the zoom took it")


func test_the_plain_wheel_is_left_for_another_binding() -> void:
    var fov:float = _view.fov

    await _mouse(MOUSE_BUTTON_WHEEL_UP, true, false)
    await _mouse(MOUSE_BUTTON_WHEEL_DOWN, true, false)
    await wait_seconds(SETTLE_SECONDS)

    assert_eq(_view.fov, fov, "the plain wheel does not zoom")
    assert_eq(_probe.received, 2, "it reaches the cab's controls")


func test_looking_around_the_wheel_zooms_with_no_modifier() -> void:
    var fov:float = _view.fov

    await _mouse(MOUSE_BUTTON_RIGHT, true, false)
    await _mouse(MOUSE_BUTTON_WHEEL_UP, true, false)
    await _mouse(MOUSE_BUTTON_RIGHT, false, false)
    await wait_seconds(SETTLE_SECONDS)

    assert_almost_eq(_view.fov, fov / NOTCH, 0.001, "the right button held, the wheel up zooms in")
    assert_eq(_probe.received, 0, "the zoom took it")


func test_the_mouse_turns_the_view_down_and_right() -> void:
    await _look(LOOK_MOTION)

    assert_lt(_view.rotation_degrees.x, 0.0, "the mouse going down looks down")
    assert_lt(_view.rotation_degrees.y, 0.0, "the mouse going right looks right")


func test_an_inverted_axis_turns_the_view_the_other_way() -> void:
    ProjectSettings.set_setting(FreeLookView.INVERT_MOUSE_X_SETTING, true)
    ProjectSettings.set_setting(FreeLookView.INVERT_MOUSE_Y_SETTING, true)
    await wait_idle_frames(1)

    await _look(LOOK_MOTION)
    ProjectSettings.set_setting(FreeLookView.INVERT_MOUSE_X_SETTING, FreeLookView.INVERT_MOUSE_DEFAULT)
    ProjectSettings.set_setting(FreeLookView.INVERT_MOUSE_Y_SETTING, FreeLookView.INVERT_MOUSE_DEFAULT)

    assert_gt(_view.rotation_degrees.x, 0.0, "inverted, the mouse going down looks up")
    assert_gt(_view.rotation_degrees.y, 0.0, "inverted, the mouse going right looks left")


func test_the_held_zoom_eases_to_its_field_of_view_and_back() -> void:
    _view.hold_zoom = true
    var fov:float = _view.fov

    await _mouse(MOUSE_BUTTON_MIDDLE, true, false)
    await wait_seconds(SETTLE_SECONDS)
    assert_almost_eq(_view.fov, fov / HOLD_ZOOM, 0.001, "held, it is zoomed in by the held zoom")
    assert_eq(_probe.received, 0, "the held zoom took it")

    await _mouse(MOUSE_BUTTON_MIDDLE, false, false)
    await wait_seconds(SETTLE_SECONDS)
    assert_eq(_view.fov, fov, "let go, it is back to what it was")


func test_no_held_zoom_set_leaves_the_middle_button_alone() -> void:
    var fov:float = _view.fov

    await _mouse(MOUSE_BUTTON_MIDDLE, true, false)
    await _mouse(MOUSE_BUTTON_MIDDLE, false, false)
    await wait_seconds(SETTLE_SECONDS)

    assert_eq(_view.fov, fov, "no held zoom set, the middle button does nothing")
    assert_eq(_probe.received, 1, "it reaches the cab's controls")
