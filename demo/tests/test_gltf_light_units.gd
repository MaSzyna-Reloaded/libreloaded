extends GutTest

## A glTF model's lights (KHR_lights_punctual) in Godot's units however it is read (GltfLightUnits): a
## spot's intensity [cd] over reloaded/models/light_energy_candela its energy, a light of no range
## reloaded/models/light_default_range far, one of its own as it is; a light's falloff of its node's extras,
## with the distance of reloaded/models/light_attenuation of none; its shadows of its extras; one of the
## shape "area" an area light

const CANDELA:float = 1500.0
const OWN_RANGE:float = 25.0
## A light's falloff its node's extras give: with the distance (none) and towards its cone's edge
const FALLOFF:float = 0.0
const EDGE_FALLOFF:float = 2.0
## A light of the shape "area" its extras give, of its rectangle [m]
const AREA_SIZE:Vector2 = Vector2(10.2, 1.4)
const ENERGY_CANDELA_SETTING:String = "reloaded/models/light_energy_candela"
const DEFAULT_RANGE_SETTING:String = "reloaded/models/light_default_range"
const ATTENUATION_SETTING:String = "reloaded/models/light_attenuation"


## A model of two spots, of no range and of one of their own
func _model() -> PackedByteArray:
    var lights:Array = [
        {"type": "spot", "intensity": CANDELA, "spot": {"innerConeAngle": 0.1, "outerConeAngle": 0.3}},
        {"type": "spot", "intensity": CANDELA, "range": OWN_RANGE, "spot": {"innerConeAngle": 0.1, "outerConeAngle": 0.3}},
        {"type": "point", "intensity": CANDELA, "range": OWN_RANGE},
    ]
    var gltf:Dictionary = {
        "asset": {"version": "2.0"},
        "extensionsUsed": ["KHR_lights_punctual"],
        "extensions": {"KHR_lights_punctual": {"lights": lights}},
        "scene": 0,
        "scenes": [{"nodes": [0, 1, 2]}],
        "nodes": [
            {"name": "Unranged", "extensions": {"KHR_lights_punctual": {"light": 0}}},
            {"name": "Ranged", "extensions": {"KHR_lights_punctual": {"light": 1}},
                "extras": {"light_attenuation": FALLOFF, "light_angle_attenuation": EDGE_FALLOFF, "light_shadows": true}},
            {"name": "Area", "extensions": {"KHR_lights_punctual": {"light": 2}},
                "extras": {"light_shape": "area", "area_size": [AREA_SIZE.x, AREA_SIZE.y]}},
        ],
    }
    return JSON.stringify(gltf).to_utf8_buffer()


func test_a_spots_candelas_are_its_energy_and_its_range_the_default_of_none() -> void:
    var document:GLTFDocument = GLTFDocument.new()
    var state:GLTFState = GLTFState.new()
    assert_eq(document.append_from_buffer(_model(), "", state), OK)
    var root:Node = document.generate_scene(state)

    var unranged:SpotLight3D = root.find_child("Unranged", true, false) as SpotLight3D
    var ranged:SpotLight3D = root.find_child("Ranged", true, false) as SpotLight3D
    var energy:float = CANDELA / float(ProjectSettings.get_setting(ENERGY_CANDELA_SETTING))
    assert_almost_eq(unranged.light_energy, energy, 0.0001, "its candelas over the setting")
    assert_almost_eq(unranged.spot_range, float(ProjectSettings.get_setting(DEFAULT_RANGE_SETTING)), 0.001,
            "the default range of none")
    assert_almost_eq(ranged.spot_range, OWN_RANGE, 0.001, "its own range kept")
    root.free()


func test_a_light_s_falloff_is_its_node_s_extras() -> void:
    var document:GLTFDocument = GLTFDocument.new()
    var state:GLTFState = GLTFState.new()
    assert_eq(document.append_from_buffer(_model(), "", state), OK)
    var root:Node = document.generate_scene(state)

    var ranged:SpotLight3D = root.find_child("Ranged", true, false) as SpotLight3D
    var unranged:SpotLight3D = root.find_child("Unranged", true, false) as SpotLight3D
    assert_almost_eq(ranged.spot_attenuation, FALLOFF, 0.0001, "with the distance, as its extras give")
    assert_almost_eq(ranged.spot_angle_attenuation, EDGE_FALLOFF, 0.0001, "towards its cone's edge")
    assert_almost_eq(unranged.spot_attenuation, float(ProjectSettings.get_setting(ATTENUATION_SETTING)), 0.0001,
            "one of none of the project's setting")
    assert_true(ranged.shadow_enabled, "casting shadows, as its extras give")
    assert_false(unranged.shadow_enabled, "one of none none")
    root.free()


func test_a_light_of_the_shape_area_is_an_area_light_of_its_size() -> void:
    var document:GLTFDocument = GLTFDocument.new()
    var state:GLTFState = GLTFState.new()
    assert_eq(document.append_from_buffer(_model(), "", state), OK)
    var root:Node = document.generate_scene(state)

    var area:AreaLight3D = root.find_child("Area", true, false) as AreaLight3D
    assert_not_null(area, "an area light in place of its point")
    assert_eq(area.area_size, AREA_SIZE, "of its rectangle")
    assert_almost_eq(area.light_energy, CANDELA / float(ProjectSettings.get_setting(ENERGY_CANDELA_SETTING)), 0.0001,
            "its candelas over the setting, as a point's")
    assert_almost_eq(area.get_param(Light3D.PARAM_RANGE), OWN_RANGE, 0.001)
    assert_true(area.area_normalize_energy, "its energy kept whatever its size")
    assert_true(root.find_child("Unranged", true, false) is SpotLight3D, "the others as Godot makes them")
    root.free()


## A model read and written again keeps its lights as it gave them: a spot's candelas, no range of one
## of none, its own range of one of its own
func test_a_model_written_again_keeps_its_lights_candelas_and_ranges() -> void:
    var document:GLTFDocument = GLTFDocument.new()
    var state:GLTFState = GLTFState.new()
    assert_eq(document.append_from_buffer(_model(), "", state), OK)
    var root:Node = document.generate_scene(state)
    # written by one document: the extensions an export takes are its document's (its preflight)
    var writer:GLTFDocument = GLTFDocument.new()
    var written:GLTFState = GLTFState.new()
    assert_eq(writer.append_from_scene(root, written), OK)
    root.free()
    var glb:PackedByteArray = writer.generate_buffer(written)
    var json:Dictionary = JSON.parse_string(glb.slice(20, 20 + glb.decode_u32(12)).get_string_from_utf8())

    var lights:Array = json["extensions"]["KHR_lights_punctual"]["lights"]
    var by_intensity:Array = lights.filter(func(light:Dictionary) -> bool: return light["type"] == "spot")
    assert_eq(by_intensity.size(), 2, "both spots")
    for light:Dictionary in by_intensity:
        assert_almost_eq(float(light["intensity"]), CANDELA, 0.01, "its candelas")
    assert_eq(by_intensity.filter(func(light:Dictionary) -> bool: return light.has("range")).size(), 1,
            "a range of the one of its own alone")


## An area light written as the format has it - a point of its candelas, its shape and rectangle in
## its node's extras - and read back an area light of its size
func test_an_area_light_is_written_a_point_of_its_shape_and_read_back() -> void:
    var root:Node3D = Node3D.new()
    var area:AreaLight3D = AreaLight3D.new()
    area.name = "Area"
    area.area_size = AREA_SIZE
    area.light_energy = CANDELA / float(ProjectSettings.get_setting(ENERGY_CANDELA_SETTING))
    area.light_color = Color(1.0, 0.5, 0.25)
    root.add_child(area)
    area.owner = root
    var writer:GLTFDocument = GLTFDocument.new()
    var written:GLTFState = GLTFState.new()
    assert_eq(writer.append_from_scene(root, written), OK)
    root.free()
    var glb:PackedByteArray = writer.generate_buffer(written)
    var json:Dictionary = JSON.parse_string(glb.slice(20, 20 + glb.decode_u32(12)).get_string_from_utf8())

    var light:Dictionary = json["extensions"]["KHR_lights_punctual"]["lights"][0]
    assert_eq(light["type"], "point", "a point")
    assert_almost_eq(float(light["intensity"]), CANDELA, 0.01, "of its candelas")
    var node:Dictionary = (json["nodes"] as Array).filter(func(each:Dictionary) -> bool: return each.has("extensions"))[0]
    assert_eq(node.get("extras", {}).get("light_shape"), "area", "its shape")
    assert_eq(node.get("extras", {}).get("area_size"), [AREA_SIZE.x, AREA_SIZE.y], "its rectangle")
    var reader:GLTFDocument = GLTFDocument.new()
    var read:GLTFState = GLTFState.new()
    # its JSON alone: a scene of no mesh has no data in its buffer
    json.erase("buffers")
    assert_eq(reader.append_from_buffer(JSON.stringify(json).to_utf8_buffer(), "", read), OK)
    var scene:Node = reader.generate_scene(read)
    var back:AreaLight3D = scene.find_child("Area", true, false) as AreaLight3D
    assert_not_null(back, "read back an area light")
    assert_eq(back.area_size, AREA_SIZE, "of its rectangle")
    assert_true(back.light_color.is_equal_approx(Color(1.0, 0.5, 0.25)), "of its colour")
    scene.free()
