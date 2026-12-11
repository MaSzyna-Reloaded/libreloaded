extends ReloadedGutTest

var developer_console: Node


func before_each() -> void:
    developer_console = load("res://addons/libreloaded/console/developer_console.tscn").instantiate()
    add_child_autoqfree(developer_console)


func after_each() -> void:
    get_viewport().debug_draw = Viewport.DEBUG_DRAW_DISABLED


func test_modes_are_named_after_godots_debug_draw_constants() -> void:
    var modes: Dictionary[String, int] = developer_console.debug_draw_modes()

    assert_eq(modes.get("disabled"), Viewport.DEBUG_DRAW_DISABLED)
    assert_eq(modes.get("pssm_splits"), Viewport.DEBUG_DRAW_PSSM_SPLITS)
    assert_eq(modes.get("directional_shadow_atlas"), Viewport.DEBUG_DRAW_DIRECTIONAL_SHADOW_ATLAS)


func test_mode_is_set_on_the_consoles_viewport() -> void:
    developer_console.console_debug_draw("pssm_splits")

    assert_eq(get_viewport().debug_draw, Viewport.DEBUG_DRAW_PSSM_SPLITS)


func test_off_draws_the_view_as_it_is_again() -> void:
    developer_console.console_debug_draw("directional_shadow_atlas")
    # the console passes "off" as false (console.gd, _FALSE_TOKENS)
    developer_console.console_debug_draw(false)

    assert_eq(get_viewport().debug_draw, Viewport.DEBUG_DRAW_DISABLED)


func test_unknown_mode_leaves_the_view_as_it_is() -> void:
    developer_console.console_debug_draw("pssm_splits")
    developer_console.console_debug_draw("no_such_mode")

    assert_eq(get_viewport().debug_draw, Viewport.DEBUG_DRAW_PSSM_SPLITS)
