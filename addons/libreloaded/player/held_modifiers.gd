extends RefCounted
class_name HeldModifiers

## The modifier keys held as the system says it with every input event - a key's, the mouse's - not as
## the key events seen: a release while the window had no focus never reaches it, and a modifier taken
## of the events alone stays held till pressed again. The next event of any kind sets it right. A
## modifier's own key event says it of itself: pressed or released.

var shift:bool = false
## Ctrl, or Command on macOS, or Meta
var command_or_control:bool = false


## The modifiers of an input event taken; an event of none (a joypad's) leaves them
func take(event:InputEvent) -> void:
    var modified:InputEventWithModifiers = event as InputEventWithModifiers
    if not modified:
        return
    shift = modified.shift_pressed
    command_or_control = modified.is_command_or_control_pressed() or modified.meta_pressed
    var key:InputEventKey = event as InputEventKey
    if not key:
        return
    match key.keycode:
        KEY_SHIFT:
            shift = key.pressed
        KEY_CTRL, KEY_META:
            command_or_control = key.pressed
