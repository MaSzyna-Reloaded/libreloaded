extends ReloadedGutTest

## SceneryServer.build_model() places a model of the data as a Node3D stands: turned, then scaled along its own
## axes - a turned model shortened along its length keeps its sides square

const BACKEND: StringName = &"scene"
const MODEL: String = "res://tests/fixtures/scene_model.tscn"
## A model turned a quarter round Y - its own Z along the world's X - and halved along its own Z
const TURN: Vector3 = Vector3(0.0, PI / 2.0, 0.0)
const SHORTENED: Vector3 = Vector3(1.0, 1.0, 0.5)
const PLACE: Vector3 = Vector3(10.0, 2.0, -3.0)
const TOLERANCE: float = 0.0001

var _instance: RID = RID()


func after_each() -> void:
    if _instance.is_valid():
        ModelRenderingServer.instance_free(_instance)
    _instance = RID()


func test_a_turned_model_is_scaled_along_its_own_axes() -> void:
    var data: ModelData = ModelData.new()
    data.rendering_backend = BACKEND
    data.model = MODEL
    data.rotation = TURN
    data.scale = SHORTENED
    data.position = PLACE

    _instance = SceneryServer.build_model(data, MODEL, get_viewport().world_3d)

    assert_true(_instance.is_valid(), "the model placed")
    var placed: Transform3D = ModelRenderingServer.instance_get_transform(_instance)
    assert_almost_eq(placed.origin, PLACE, Vector3.ONE * TOLERANCE, "at its position")
    # its own Z (its length) turned onto the world's X and halved, its own X (its width) whole
    assert_almost_eq(placed.basis.z, Vector3.RIGHT * SHORTENED.z, Vector3.ONE * TOLERANCE, "shortened along its length")
    assert_almost_eq(placed.basis.x.length(), SHORTENED.x, TOLERANCE, "its width whole")
    assert_almost_eq(placed.basis.x.dot(placed.basis.z), 0.0, TOLERANCE, "its sides square, not skewed")
