extends GutTest

## The modifier keys held as the system says them with every event (HeldModifiers): a modifier's own key
## says it of itself, any other event by its flags - so a release missed while the window had no focus
## is set right by the next event, a mouse's motion too


func _key(keycode:Key, pressed:bool, shift:bool = false, ctrl:bool = false) -> InputEventKey:
    var key:InputEventKey = InputEventKey.new()
    key.keycode = keycode
    key.pressed = pressed
    key.shift_pressed = shift
    key.ctrl_pressed = ctrl
    return key


func test_a_modifier_is_held_from_its_press_to_its_release() -> void:
    var held:HeldModifiers = HeldModifiers.new()
    held.take(_key(KEY_SHIFT, true))
    assert_true(held.shift)
    held.take(_key(KEY_SHIFT, false, true))
    assert_false(held.shift, "its release, its flag still set on it")
    held.take(_key(KEY_CTRL, true))
    assert_true(held.command_or_control)


func test_a_release_missed_is_set_right_by_the_next_motion() -> void:
    var held:HeldModifiers = HeldModifiers.new()
    held.take(_key(KEY_SHIFT, true))
    # Shift let go in another window: no release comes; the mouse moves here again
    var motion:InputEventMouseMotion = InputEventMouseMotion.new()
    held.take(motion)

    assert_false(held.shift, "no more held")
