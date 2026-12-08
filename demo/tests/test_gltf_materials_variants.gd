extends GutTest

## A glTF model's material variants (KHR_materials_variants) read as its paintings
## (GltfMaterialsVariants): each mesh's node keeps its surfaces' material of each painting, the root
## the paintings' names; an instance is drawn in the painting set (instance_set_painting()), in its
## own materials of none

const BACKEND:StringName = &"scene"
## Where the model is saved for the backend to load it of
const MODEL:String = "user://gltf_materials_variants.scn"
const PAINTINGS:PackedStringArray = ["red", "blue"]
## The materials of the model: its own, and the one of each painting
const OWN_MATERIAL:String = "Paint"
const RED_MATERIAL:String = "Red"
const BLUE_MATERIAL:String = "Blue"
const MESH_NODE:String = "Bench"
## The metadata a mesh's node keeps its paintings' materials in, and the root the paintings' names
const VARIANTS_META:StringName = &"materials_variants"
const PAINTINGS_META:StringName = &"paintings"

var _instance:RID = RID()


func after_each() -> void:
    if _instance.is_valid():
        ModelRenderingServer.instance_free(_instance)
    _instance = RID()
    if FileAccess.file_exists(MODEL):
        DirAccess.remove_absolute(ProjectSettings.globalize_path(MODEL))


## A model of a triangle in its own material, red in the painting "red" and blue in "blue"
func _model() -> PackedByteArray:
    var positions:PackedFloat32Array = [0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0]
    var bytes:PackedByteArray = positions.to_byte_array()
    var variants:Array = []
    for painting:String in PAINTINGS:
        variants.append({"name": painting})
    var gltf:Dictionary = {
        "asset": {"version": "2.0"},
        "extensionsUsed": ["KHR_materials_variants"],
        "extensions": {"KHR_materials_variants": {"variants": variants}},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": MESH_NODE, "mesh": 0}],
        "materials": [{"name": OWN_MATERIAL}, {"name": RED_MATERIAL}, {"name": BLUE_MATERIAL}],
        "meshes": [{"primitives": [{
            "attributes": {"POSITION": 0},
            "material": 0,
            "extensions": {"KHR_materials_variants": {"mappings": [
                {"material": 1, "variants": [0]},
                {"material": 2, "variants": [1]},
            ]}},
        }]}],
        "buffers": [{"byteLength": bytes.size(),
            "uri": "data:application/octet-stream;base64," + Marshalls.raw_to_base64(bytes)}],
        "bufferViews": [{"buffer": 0, "byteLength": bytes.size()}],
        "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3",
            "min": [0.0, 0.0, 0.0], "max": [1.0, 1.0, 0.0]}],
    }
    return JSON.stringify(gltf).to_utf8_buffer()


func _scene() -> Node:
    var document:GLTFDocument = GLTFDocument.new()
    var state:GLTFState = GLTFState.new()
    assert_eq(document.append_from_buffer(_model(), "", state), OK)
    return document.generate_scene(state)


func test_a_meshs_node_keeps_its_surfaces_material_of_each_painting() -> void:
    var root:Node = _scene()

    var mesh:Node = root.find_child(MESH_NODE, true, false)
    var variants:Dictionary = mesh.get_meta(VARIANTS_META)
    assert_eq((variants["red"][0] as Material).resource_name, RED_MATERIAL, "red of the painting red")
    assert_eq((variants["blue"][0] as Material).resource_name, BLUE_MATERIAL, "blue of the painting blue")
    assert_eq(root.get_meta(PAINTINGS_META), PAINTINGS, "the paintings in their order")
    root.free()


## The material its mesh is drawn with, built as nodes under an attached node
func _drawn_material(painting:StringName) -> Material:
    var root:Node = _scene()
    var scene:PackedScene = PackedScene.new()
    scene.pack(root)
    root.free()
    assert_eq(ResourceSaver.save(scene, MODEL), OK)
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, ModelRenderingServer.model_load(BACKEND, MODEL),
            ModelRenderingServer.INSTANCER_NODES, ModelRenderingServer.INSTANCE_KIND_STATIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_set_painting(_instance, painting)
    ModelRenderingServer.instance_build(_instance)
    var mesh:MeshInstance3D = attached.find_child(MESH_NODE, true, false) as MeshInstance3D
    var drawn:Material = mesh.get_surface_override_material(0)
    return drawn if drawn else mesh.mesh.surface_get_material(0)


func test_an_instance_is_drawn_in_its_painting() -> void:
    assert_eq(_drawn_material(&"blue").resource_name, BLUE_MATERIAL)


func test_an_instance_of_no_painting_is_drawn_in_its_own_materials() -> void:
    assert_eq(_drawn_material(&"").resource_name, OWN_MATERIAL)


## A painting of materials given (an editor's not written yet) drawn in place of the model's own; the
## material overrides (a display's) drawn over it
func test_an_instance_is_drawn_in_the_painting_materials_given() -> void:
    _drawn_material(&"")
    var own:Material = ModelRenderingServer.instance_get_materials(_instance)[0]
    var painted:StandardMaterial3D = StandardMaterial3D.new()
    painted.resource_name = "Painted"

    ModelRenderingServer.instance_set_painting_materials(_instance, {own: painted})

    assert_eq(_material_now(own).resource_name, "Painted", "the painting given")
    var display:StandardMaterial3D = StandardMaterial3D.new()
    display.resource_name = "Display"
    ModelRenderingServer.instance_set_material_overrides(_instance, {own: display})
    assert_eq(_material_now(own).resource_name, "Display", "a display over it")
    ModelRenderingServer.instance_set_painting_materials(_instance, {})
    ModelRenderingServer.instance_set_material_overrides(_instance, {})
    assert_eq(_material_now(own).resource_name, OWN_MATERIAL, "its own again")


## The material the instance's mesh is drawn with now
func _material_now(own:Material) -> Material:
    for node:Node in get_children():
        var mesh:MeshInstance3D = node.find_child(MESH_NODE, true, false) as MeshInstance3D
        if mesh:
            var drawn:Material = mesh.get_surface_override_material(0)
            return drawn if drawn else mesh.mesh.surface_get_material(0)
    return own
