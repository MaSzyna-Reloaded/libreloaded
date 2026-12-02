extends GutTest

## A glTF model's sounds (KHR_audio_emitter) read as gnd-sfx players of their emitters (GltfAudioEmitters):
## a node's emitter a player under it of a bank of one event of its file beside the glTF, looped as its
## source says, heard as its emitter's distances say

const DIRECTORY:String = "user://gltf_audio_emitters"
const SOUND_FILE:String = "hum.wav"


func _model() -> String:
    DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(DIRECTORY))
    var sound:AudioStreamWAV = AudioStreamWAV.new()
    sound.format = AudioStreamWAV.FORMAT_16_BITS
    sound.mix_rate = 8000
    var data:PackedByteArray = PackedByteArray()
    data.resize(1600)
    sound.data = data
    sound.save_to_wav(ProjectSettings.globalize_path(DIRECTORY.path_join(SOUND_FILE)))
    var gltf:Dictionary = {
        "asset": {"version": "2.0"},
        "extensionsUsed": ["KHR_audio_emitter"],
        "extensions": {"KHR_audio_emitter": {
            "audio": [{"uri": SOUND_FILE, "mimeType": "audio/wav"}],
            "sources": [{"gain": 0.5, "loop": true, "audio": 0}],
            "emitters": [{"type": "positional", "gain": 0.8, "sources": [0],
                    "positional": {"distanceModel": "exponential", "refDistance": 2.0, "maxDistance": 11.0}}],
        }},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "Bell", "extensions": {"KHR_audio_emitter": {"emitter": 0}}}],
    }
    var path:String = ProjectSettings.globalize_path(DIRECTORY.path_join("bell.gltf"))
    var file:FileAccess = FileAccess.open(path, FileAccess.WRITE)
    file.store_string(JSON.stringify(gltf))
    file.close()
    return path


func test_a_node_s_emitter_is_kept_on_it_and_played_by_a_gnd_sfx_player() -> void:
    var document:GLTFDocument = GLTFDocument.new()
    var state:GLTFState = GLTFState.new()
    assert_eq(document.append_from_file(_model(), state), OK)
    var root:Node = document.generate_scene(state)
    var bell:Node = root.find_child("Bell", true, false)
    var sounds:Array = bell.get_meta(&"sounds", []) if bell else []
    assert_eq(sounds.size(), 1, "its source kept on its node")
    if sounds.is_empty():
        root.free()
        return
    var sound:Dictionary = sounds[0]
    assert_true(sound["stream"] is AudioStreamWAV, "of its file")

    var player:SfxPlayer3D = GltfAudioEmitters.player_make(sound["stream"], sound["source"], sound["emitter"]) as SfxPlayer3D

    assert_not_null(player, "a gnd-sfx player")
    if player:
        var event:SfxEvent = player.bank.get_event(&"sound")
        assert_not_null(event, "of one event")
        if event:
            assert_eq(((event.clips[0] as SfxClip).stream as AudioStreamWAV).loop_mode, AudioStreamWAV.LOOP_FORWARD, "looped")
            assert_almost_eq(event.master_track.volume_db, linear_to_db(0.4), 0.001, "its source's and emitter's gain")
        assert_eq(player.attenuation_model, AudioStreamPlayer3D.ATTENUATION_INVERSE_SQUARE_DISTANCE, "exponential")
        assert_almost_eq(player.unit_size, 2.0, 0.001, "full to its reference distance")
        assert_eq(player.max_distance, 11, "heard to its distance")
        player.free()
    root.free()
