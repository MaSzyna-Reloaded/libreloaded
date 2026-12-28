extends ReloadedGutTest

## The cab's models are drawn on Cabin3D.CABIN_LAYER alone, so a camera can leave the cab out

const BACKEND:StringName = &"scene"
const MODEL:String = "res://tests/fixtures/scene_model.tscn"


func test_the_models_of_a_cab_are_on_the_cabin_layer() -> void:
    var cabin:Cabin3D = Cabin3D.new()
    var model:ReloadedModel3D = ReloadedModel3D.new()
    var outside:ReloadedModel3D = ReloadedModel3D.new()
    var wrapper:Node3D = Node3D.new()
    wrapper.add_child(model)
    cabin.add_child(wrapper)
    add_child_autofree(cabin)
    add_child_autofree(outside)

    assert_eq(model.layers, Cabin3D.CABIN_LAYER, "a model deep in the cab")
    assert_eq(outside.layers, 1, "a model out of it stays where it was")


func test_an_internal_child_and_a_model_added_later_are_on_the_cabin_layer() -> void:
    var cabin:Cabin3D = Cabin3D.new()
    var generated:Node3D = Node3D.new()
    var internal:ReloadedModel3D = ReloadedModel3D.new()
    generated.add_child(internal)
    # a generated cab is an internal child, as MaszynaDynamicTrainCabin makes it
    cabin.add_child(generated, false, Node.INTERNAL_MODE_BACK)
    add_child_autofree(cabin)
    var later:ReloadedModel3D = ReloadedModel3D.new()
    cabin.add_child(later)

    assert_eq(internal.layers, Cabin3D.CABIN_LAYER, "a model of an internal child")
    assert_eq(later.layers, Cabin3D.CABIN_LAYER, "a model added after the cab is ready")


func test_an_instance_of_a_cab_model_is_drawn_on_the_cabin_layer() -> void:
    var cabin:Cabin3D = Cabin3D.new()
    var model:ReloadedModel3D = ReloadedModel3D.new()
    cabin.add_child(model)
    add_child_autofree(cabin)
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    var instance:RID = ModelRenderingServer.instance_create(
            BACKEND, ModelRenderingServer.model_load(BACKEND, MODEL), ModelRenderingServer.INSTANCER_NODES, ModelRenderingServer.INSTANCE_KIND_DYNAMIC)
    # the cab's model gets its instance after the cab is ready, as a model loaded on the side does
    model.set_model_instance(instance)
    ModelRenderingServer.instance_attach_object_instance_id(instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(instance)

    var meshes:Array[Node] = attached.find_children("*", "MeshInstance3D", true, false)
    assert_gt(meshes.size(), 0)
    for mesh:Node in meshes:
        assert_eq((mesh as MeshInstance3D).layers, Cabin3D.CABIN_LAYER)
    ModelRenderingServer.instance_free(instance)
