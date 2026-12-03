extends ReloadedGutTest

## A model's clips played by channels (the model format's playback, 4.9), their extras kept as glTF
## is read (GltfAnimationExtras); a clip of the world's clock (clock.minute) turning its hand as the
## simulation's time of day is set - the instance listening to the clock as often as it reads it

const BACKEND:StringName = &"scene"
const DIRECTORY:String = "user://model_clock"
const MODEL:String = "clock.gltf"
## The minute hand's clip: a whole turn over the hour, the clip's time its minutes
const HOUR_TURN:float = TAU
const MINUTES:float = 60.0
const TIME_OF_DAY:float = 10.25

var _instance:RID = RID()
var _time_of_day:float = 0.0


func before_each() -> void:
    _time_of_day = SimulationServer.time_of_day
    DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(DIRECTORY))


func after_each() -> void:
    if _instance.is_valid():
        ModelRenderingServer.instance_free(_instance)
    _instance = RID()
    SimulationServer.time_of_day = _time_of_day
    var directory:String = ProjectSettings.globalize_path(DIRECTORY)
    for file:String in DirAccess.get_files_at(directory):
        DirAccess.remove_absolute(directory.path_join(file))
    DirAccess.remove_absolute(directory)


## A clock of a minute hand turned by a clip over MINUTES s, the clip played of clock.minute
func _clock() -> PackedScene:
    var root:Node3D = Node3D.new()
    root.name = "Clock"
    var hand:MeshInstance3D = MeshInstance3D.new()
    hand.name = "Hand"
    hand.mesh = BoxMesh.new()
    root.add_child(hand)
    hand.owner = root
    var player:AnimationPlayer = AnimationPlayer.new()
    player.name = "Player"
    root.add_child(player)
    player.owner = root
    var clip:Animation = Animation.new()
    clip.length = MINUTES
    var track:int = clip.add_track(Animation.TYPE_ROTATION_3D)
    clip.track_set_path(track, NodePath("Hand"))
    for quarter:int in 5:
        clip.rotation_track_insert_key(track, MINUTES * quarter / 4.0, Quaternion(Vector3.FORWARD, HOUR_TURN * quarter / 4.0))
    var library:AnimationLibrary = AnimationLibrary.new()
    library.add_animation(&"minute", clip)
    player.add_animation_library(&"", library)
    var document:GLTFDocument = GLTFDocument.new()
    var state:GLTFState = GLTFState.new()
    document.append_from_scene(root, state)
    var path:String = ProjectSettings.globalize_path(DIRECTORY).path_join(MODEL)
    document.write_to_filesystem(state, path)
    root.free()
    var gltf:Dictionary = JSON.parse_string(FileAccess.get_file_as_string(path))
    gltf["animations"][0]["extras"] = {"playback": {"mode": "position", "source": "clock.minute",
            "input": [0, MINUTES], "time": [0, MINUTES], "default": 0}}
    FileAccess.open(path, FileAccess.WRITE).store_string(JSON.stringify(gltf))
    var read:GLTFDocument = GLTFDocument.new()
    var read_state:GLTFState = GLTFState.new()
    assert_eq(read.append_from_file(path, read_state), OK)
    var scene:Node = read.generate_scene(read_state)
    var packed:PackedScene = PackedScene.new()
    packed.pack(scene)
    scene.free()
    return packed


func test_a_clip_s_extras_are_kept_on_its_animation() -> void:
    var scene:Node = _clock().instantiate()
    var player:AnimationPlayer = scene.find_children("*", "AnimationPlayer", true, false)[0]
    var extras:Dictionary = player.get_animation(player.get_animation_list()[0]).get_meta(&"extras", {})
    assert_eq(extras.get("playback", {}).get("source"), "clock.minute", "its playback kept")
    scene.free()


func test_a_clock_s_hand_turns_with_the_time_of_day() -> void:
    var attached:Node3D = Node3D.new()
    add_child_autofree(attached)
    _instance = ModelRenderingServer.instance_create(BACKEND, _clock(), ModelRenderingServer.INSTANCER_NODES,
            ModelRenderingServer.INSTANCE_KIND_STATIC)
    ModelRenderingServer.instance_attach_object_instance_id(_instance, attached.get_instance_id())
    ModelRenderingServer.instance_build(_instance)
    # listening once read on the main thread
    await wait_process_frames(3)

    SimulationServer.time_of_day = TIME_OF_DAY

    var hand:Node3D = attached.find_child("Hand", true, false)
    var minutes:float = fmod(TIME_OF_DAY * MINUTES, MINUTES)
    var turned:Quaternion = Quaternion(Vector3.FORWARD, HOUR_TURN * minutes / MINUTES)
    assert_true(hand.quaternion.is_equal_approx(turned) or hand.quaternion.is_equal_approx(-turned),
            "a quarter round at a quarter past: %s" % hand.quaternion)


func test_the_world_s_channels_are_listed_for_editors() -> void:
    assert_eq(ModelRenderingServer.world_get_channels(),
            PackedStringArray(["clock.second", "clock.minute", "clock.hour12", "clock.hour24"]), "the clock's")
