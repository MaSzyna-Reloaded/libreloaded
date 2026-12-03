extends ReloadedGutTest

## A model's display (the model format's display, 4.17) drawn by DynamicTextureServer: a type's inputs
## of the instance's context, overridden by its channels display.<input>, drawn in a style's Lua
## script into a texture shared by the instances showing the same; the vehicles' head and side
## displays registered of their trains' runs

const BACKEND:StringName = &"scene"
const TYPE:StringName = &"test.display"
const STYLE:StringName = &"test_style"
const STYLE_SCRIPT:String = "res://tests/fixtures/drawing/display_style.lua"
## A style of another type's
const OTHER_STYLE:StringName = &"other_style"
## The core's name board, its style drawing the name as long as it needs
const NAME_BOARD:String = "station.name_board"
const NAME_BOARD_STYLE:String = "name_board"
const NAME_BOARD_SIZE:Array = [32, 16]
## The shader the world hands the displays (EnvironmentNode)
const DISPLAY_SHADER:String = "res://addons/libreloaded/displays/display.gdshader"
const CONTEXT_DESTINATION:String = "Gdynia"

var _instances:Array[RID] = []
## The node each instance of a board is built under
var _attached:Dictionary[RID, Node3D] = {}


func before_all() -> void:
    DynamicTextureServer.display_set_shader(load(DISPLAY_SHADER))


func after_all() -> void:
    DynamicTextureServer.display_set_shader(null)


func before_each() -> void:
    DynamicTextureServer.type_register(TYPE, PackedStringArray(["to"]), _resolve)
    DynamicTextureServer.style_register(STYLE, STYLE_SCRIPT, PackedStringArray([String(TYPE)]))
    DynamicTextureServer.style_register(OTHER_STYLE, STYLE_SCRIPT, PackedStringArray(["other.display"]))


func after_each() -> void:
    for instance:RID in _instances:
        ModelRenderingServer.instance_free(instance)
    _instances.clear()
    DynamicTextureServer.type_unregister(TYPE)
    DynamicTextureServer.style_unregister(STYLE)
    DynamicTextureServer.style_unregister(OTHER_STYLE)


func _resolve(context:Variant) -> Dictionary:
    return {"to": CONTEXT_DESTINATION} if context == true else {}


## A model of a board whose material is a display of `type` drawn in `style` (a name or an array)
func _board(type:Variant = String(TYPE), style:Variant = String(STYLE)) -> PackedScene:
    var root:Node3D = Node3D.new()
    var board:MeshInstance3D = MeshInstance3D.new()
    board.name = "Board"
    board.mesh = QuadMesh.new()
    var material:StandardMaterial3D = StandardMaterial3D.new()
    material.set_meta(&"extras", {"display": {"type": type, "style": style, "size": [32, 8]}})
    board.mesh.surface_set_material(0, material)
    root.add_child(board)
    board.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    return scene


## A board's instance of the context, built as nodes; its display's texture
func _shown(model:PackedScene, context:Variant, channels:Dictionary = {}) -> Texture2D:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var instance:RID = ModelRenderingServer.instance_create(BACKEND, model, ModelRenderingServer.INSTANCER_NODES,
            ModelRenderingServer.INSTANCE_KIND_STATIC)
    _instances.append(instance)
    ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())
    DynamicTextureServer.instance_set_context(instance, context)
    ModelRenderingServer.instance_set_channels(instance, channels)
    ModelRenderingServer.instance_build(instance)
    var board:MeshInstance3D = attached.find_child("Board", true, false)
    var material:ShaderMaterial = board.get_surface_override_material(0) if board else null
    return material.get_shader_parameter(&"drawing") if material else null


func test_a_display_is_drawn_of_its_context_and_shared() -> void:
    watch_signals(ScenarioScriptServer)
    var model:PackedScene = _board()
    var first:Texture2D = _shown(model, true)
    var second:Texture2D = _shown(model, true)
    var other:Texture2D = _shown(model, false, {"display.to": "Hel"})

    assert_true(first is DrawingTexture, "drawn")
    assert_eq(first.get_size(), Vector2(32, 8), "at its size")
    assert_same(first, second, "one texture of the same inputs")
    assert_not_same(first, other, "another of other inputs, a channel's over the context's")
    assert_eq(DynamicTextureServer.type_resolve(TYPE, false, {"to": "Hel"}), {"to": "Hel"}, "the channel's input")
    assert_signal_not_emitted(ScenarioScriptServer, "script_error", "the style's script drew it")


## A display naming a type and a style no one registered, the general ones after them as a class
## list does: drawn of the first known of each; of none known its material's own texture stays
func test_a_display_is_drawn_of_the_first_type_and_style_known() -> void:
    assert_eq(DynamicTextureServer.type_find(["unknown.board", String(TYPE)]), TYPE, "the general type")
    assert_eq(DynamicTextureServer.style_find(["unknown_style", String(STYLE)], TYPE), STYLE, "the general style")
    assert_eq(DynamicTextureServer.style_find([String(OTHER_STYLE), String(STYLE)], TYPE), STYLE,
            "never a style of another type")
    var fallen:Texture2D = _shown(_board(["unknown.board", String(TYPE)], ["unknown_style", String(STYLE)]), true)
    assert_same(fallen, _shown(_board(), true), "drawn as of the general ones")
    assert_null(_shown(_board("unknown.board", String(STYLE)), true), "a known style of no known type draws nothing")
    assert_null(_shown(_board(String(TYPE), ""), true), "nor a type of no style")


func test_the_types_and_styles_are_listed() -> void:
    assert_has(DynamicTextureServer.type_get_list(), "vehicle.head_display", "the head display")
    assert_has(DynamicTextureServer.type_get_list(), "vehicle.side_display", "the side display")
    assert_has(DynamicTextureServer.type_get_inputs(&"vehicle.side_display"), "wagon", "of the wagon's number")
    assert_has(DynamicTextureServer.style_get_list(), String(STYLE), "a style registered")
    assert_eq(DynamicTextureServer.type_resolve(&"vehicle.head_display", RID(), {}).get("to"), "",
            "nothing of no vehicle")


## A platform's display: the next departure from its station - its time, number, destination - of the
## context a placed model is handed ({station, platform, track}), the next ones after it
func test_a_platform_display_shows_the_next_departures_from_its_station() -> void:
    var here:RID = StationServer.station_create()
    StationServer.station_set_name(here, "Bydgoszcz Gł.")
    var there:RID = StationServer.station_create()
    StationServer.station_set_name(there, "Gdynia Gł.")
    var timetable:RID = StationServer.timetable_create()
    StationServer.timetable_set_train_category(timetable, "Os")
    StationServer.timetable_set_train_label(timetable, "91234")
    StationServer.timetable_set_destination(timetable, there)
    StationServer.timetable_add_entry(timetable, here, 10.0, 10.25)
    StationServer.timetable_add_entry(timetable, there, 12.0, 12.0)
    var trainset:RID = RailVehicleServer.trainset_create()
    var run:RID = StationServer.run_create(timetable, trainset)

    var inputs:Dictionary = DynamicTextureServer.type_resolve(&"station.platform_display",
            {"station": "Bydgoszcz Gł.", "platform": "2", "track": "3"}, {})

    assert_eq(inputs.get("time"), "10:15", "its departure")
    assert_eq(inputs.get("number"), "Os 91234", "its train")
    assert_eq(inputs.get("to"), "Gdynia Gł.", "its destination")
    assert_eq(inputs.get("platform"), "2", "the platform of the placement")
    StationServer.run_free(run)
    RailVehicleServer.trainset_free(trainset)
    StationServer.timetable_free(timetable)
    StationServer.station_free(there)
    StationServer.station_free(here)


## A board of a name, its middle repeated: the core's name board across the copies, as many of them as
## its name needs, a longer name more - the texture as wide as all of them, its front and its back of
## one material, the shader reading it in each one's order
func test_a_name_board_is_as_long_as_its_name() -> void:
    var model:PackedScene = _repeated_board()
    var short:RID = _instance_of(model, {"station": "Ed"})
    var long:RID = _instance_of(model, {"station": "Czechowice-Dziedzice Południowe"})

    var short_length:float = ModelRenderingServer.instance_get_aabb(short).size.x
    var long_length:float = ModelRenderingServer.instance_get_aabb(long).size.x
    assert_gt(long_length, short_length, "a longer name a longer board")
    var texture:Texture2D = _drawn_texture(long)
    assert_eq(texture.get_width() % int(NAME_BOARD_SIZE[0]), 0, "a slice of the texture each copy")
    assert_gt(texture.get_width(), int(NAME_BOARD_SIZE[0]), "the texture across the copies")
    assert_eq(DynamicTextureServer.style_get_types(NAME_BOARD_STYLE), PackedStringArray([NAME_BOARD]),
            "the core's style of the name board")
    # the first copy - the part's own - the first slice of the front, the last of the back
    var count:int = texture.get_width() / int(NAME_BOARD_SIZE[0])
    var material:ShaderMaterial = (_attached[long].find_child("Middle", true, false) as MeshInstance3D) \
            .get_surface_override_material(0)
    assert_eq(material.get_shader_parameter(&"copy_count"), float(count), "the shader slicing it of the count")
    assert_eq(material.get_shader_parameter(&"step_direction"), Vector3.RIGHT,
            "the way the copies go, a face's slice in the order its texture runs")
    assert_eq(ModelRenderingServer.instance_get_repeat(long)["count"], count, "drawn as many times")
    assert_eq(ModelRenderingServer.instance_get_repeat(long)["step"], Vector3.RIGHT, "a step of 1 m along x")


## A board's middle repeated along x, a step of 1 m, its face a name board
func _repeated_board() -> PackedScene:
    var root:Node3D = Node3D.new()
    var middle:MeshInstance3D = MeshInstance3D.new()
    middle.name = "Middle"
    middle.set_meta(&"extras", {"repeat": "middle", "repeat_pitch": 1.0, "repeat_count": 1, "repeat_fit": true})
    var material:StandardMaterial3D = StandardMaterial3D.new()
    material.set_meta(&"extras", {"display": {"type": [NAME_BOARD], "style": [NAME_BOARD_STYLE],
            "size": NAME_BOARD_SIZE}})
    middle.mesh = _two_faced_segment(material)
    root.add_child(middle)
    middle.owner = root
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    return scene


## A segment 1 m long of two faces of one material: the front, its u along +x, and the back seen
## from the other side, its u along -x
func _two_faced_segment(material:Material) -> ArrayMesh:
    var points:PackedVector3Array = [Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(1, 1, 0), Vector3(0, 1, 0),
            Vector3(1, 0, -0.1), Vector3(0, 0, -0.1), Vector3(0, 1, -0.1), Vector3(1, 1, -0.1)]
    var uvs:PackedVector2Array = [Vector2(0, 1), Vector2(1, 1), Vector2(1, 0), Vector2(0, 0),
            Vector2(0, 1), Vector2(1, 1), Vector2(1, 0), Vector2(0, 0)]
    var arrays:Array = []
    arrays.resize(Mesh.ARRAY_MAX)
    arrays[Mesh.ARRAY_VERTEX] = points
    arrays[Mesh.ARRAY_TEX_UV] = uvs
    arrays[Mesh.ARRAY_INDEX] = PackedInt32Array([0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7])
    var mesh:ArrayMesh = ArrayMesh.new()
    mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
    mesh.surface_set_material(0, material)
    return mesh


func _instance_of(model:PackedScene, context:Variant) -> RID:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var instance:RID = ModelRenderingServer.instance_create(BACKEND, model, ModelRenderingServer.INSTANCER_NODES,
            ModelRenderingServer.INSTANCE_KIND_STATIC)
    _instances.append(instance)
    _attached[instance] = attached
    ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())
    DynamicTextureServer.instance_set_context(instance, context)
    ModelRenderingServer.instance_build(instance)
    return instance


## The texture an instance's display is drawn with
func _drawn_texture(instance:RID) -> Texture2D:
    var attached:Node3D = _attached[instance]
    var middle:MeshInstance3D = attached.find_child("Middle", true, false)
    var material:ShaderMaterial = middle.get_surface_override_material(0) if middle else null
    return material.get_shader_parameter(&"drawing") if material else null
