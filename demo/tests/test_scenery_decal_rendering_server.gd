extends ReloadedGutTest

## A decal is drawn by SceneryDecalRenderingServer while the camera is within its range. One in view
## whose stamp is not pinned yet waits for the stamp (stamp_set()) and is built then; freeing it clears
## it. The stamp's picture is pinned by its id: a decal of it keeps the picture the stamp was pinned with.

const STREAM_TIMEOUT_SEC:float = 5.0
const STAMP:StringName = &"stamp#1"
## The picture of a stamp in the tests: a few pixels, drawn nowhere but in the decal atlas
const PICTURE_SIZE:int = 4


func _picture() -> ImageTexture:
    return ImageTexture.create_from_image(Image.create(PICTURE_SIZE, PICTURE_SIZE, false, Image.FORMAT_RGBA8))


func _decal() -> DecalData:
    var data:DecalData = DecalData.new()
    data.stamp = STAMP
    data.size = Vector3.ONE
    return data


## A decal at the camera, whose stamp is pinned after it is put: built once the stamp is there
func test_a_decal_in_view_is_built_once_its_stamp_is_pinned() -> void:
    var camera:Camera3D = add_child_autoqfree(Camera3D.new())
    SceneryStreamingServer.streaming_set_camera(camera.get_instance_id())
    var built:Array[RID] = []
    var cleared:Array[RID] = []
    var on_built:Callable = func(decal:RID) -> void: built.append(decal)
    var on_cleared:Callable = func(decal:RID) -> void: cleared.append(decal)
    SceneryDecalRenderingServer.decal_built.connect(on_built)
    SceneryDecalRenderingServer.decal_cleared.connect(on_cleared)

    var decal:RID = SceneryDecalRenderingServer.decal_create(_decal(), camera.get_world_3d().scenario)
    assert_true(decal.is_valid())
    SceneryDecalRenderingServer.stamp_set(STAMP, _picture())
    await wait_until(func() -> bool: return built.size() > 0, STREAM_TIMEOUT_SEC)
    assert_eq(built, [decal] as Array[RID], "built in view, its stamp pinned")

    SceneryDecalRenderingServer.decal_free(decal)
    assert_eq(cleared, [decal] as Array[RID], "cleared as it is freed")
    SceneryDecalRenderingServer.decal_built.disconnect(on_built)
    SceneryDecalRenderingServer.decal_cleared.disconnect(on_cleared)
    SceneryDecalRenderingServer.stamp_free(STAMP)
    SceneryStreamingServer.streaming_set_camera(0)
