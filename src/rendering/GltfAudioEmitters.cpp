#include "rendering/GltfAudioEmitters.hpp"

#include <godot_cpp/classes/audio_stream_ogg_vorbis.hpp>
#include <godot_cpp/classes/audio_stream_player3d.hpp>
#include <godot_cpp/classes/audio_stream_wav.hpp>
#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/gltf_buffer_view.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

namespace godot {
    namespace {
        const char *const EXTENSIONS_KEY = "extensions";
        const char *const AUDIO_KEY = "audio";
        const char *const SOURCES_KEY = "sources";
        const char *const EMITTERS_KEY = "emitters";
        const char *const EMITTER_KEY = "emitter";
        const char *const URI_KEY = "uri";
        const char *const MIME_TYPE_KEY = "mimeType";
        const char *const BUFFER_VIEW_KEY = "bufferView";
        const char *const OGG_MIME_TYPE = "audio/ogg";
        const char *const OGG_EXTENSION = "ogg";
        const char *const DATA_URI = "data:";
        const char *const GAIN_KEY = "gain";
        const char *const POSITIONAL_KEY = "positional";
        const char *const DISTANCE_MODEL_KEY = "distanceModel";
        const char *const REF_DISTANCE_KEY = "refDistance";
        const char *const MAX_DISTANCE_KEY = "maxDistance";
        const char *const EXPONENTIAL_MODEL = "exponential";
        /* The least a distance is taken as [m] */
        constexpr double MIN_DISTANCE = 0.01;
        /* gnd-sfx's value: SfxParameterModulation.Target.GAIN */
        constexpr int TARGET_GAIN = 0;
    } // namespace

    /* A resource of a class of gnd-sfx (another library: made by its name), held by its reference */
    static Ref<Resource> sfx_make(const char *p_class) {
        return ClassDBSingleton::get_singleton()->instantiate(p_class);
    }

    /* An array typed of a class of gnd-sfx, as its resources' lists are */
    static Array sfx_array(const char *p_class, const Array &p_items) {
        Array typed;
        typed.set_typed(Variant::OBJECT, p_class, Variant());
        typed.append_array(p_items);
        return typed;
    }

    void GltfAudioEmitters::_bind_methods() {
        ClassDB::bind_static_method(
                "GltfAudioEmitters", D_METHOD("player_make", "stream", "source", "emitter"),
                &GltfAudioEmitters::player_make);
    }

    Node3D *GltfAudioEmitters::player_make(
            const Ref<AudioStream> &p_stream, const Dictionary &p_source, const Dictionary &p_emitter) {
        const Dictionary positional = p_emitter.get(POSITIONAL_KEY, Dictionary());
        // looped as its source says, on the stream gnd-sfx plays as it is
        const bool looped = p_source.get(SOURCE_LOOP_KEY, false);
        const Ref<AudioStreamWAV> wav = p_stream;
        if (wav.is_valid()) {
            wav->set_loop_mode(looped ? AudioStreamWAV::LOOP_FORWARD : AudioStreamWAV::LOOP_DISABLED);
            wav->set_loop_begin(0);
            wav->set_loop_end(looped ? static_cast<int32_t>(wav->get_length() * wav->get_mix_rate()) : 0);
        }
        const Ref<AudioStreamOggVorbis> ogg = p_stream;
        if (ogg.is_valid()) {
            ogg->set_loop(looped);
        }
        const Ref<Resource> clip = sfx_make("SfxClip");
        clip->set("stream", p_stream);
        const Ref<Resource> event = sfx_make("SfxEvent");
        event->set("event_name", StringName(SOUND_EVENT));
        event->set("clips", sfx_array("SfxClip", Array::make(clip)));
        // as loud as its source's and its emitter's gain, times its channel's level
        const Ref<Resource> master = event->get("master_track");
        if (master.is_valid()) {
            master->set(
                    "volume_db", Math::linear_to_db(
                                         MAX(double(p_source.get(GAIN_KEY, DEFAULT_GAIN)) *
                                                     double(p_emitter.get(GAIN_KEY, DEFAULT_GAIN)),
                                             CMP_EPSILON)));
        }
        const Ref<Resource> level = sfx_make("SfxParameterModulation");
        level->set("parameter_name", StringName(LEVEL_PARAMETER));
        level->set("target", TARGET_GAIN);
        level->set("default_value", 1.0);
        event->set("parameter_modulations", sfx_array("SfxParameterModulation", Array::make(level)));
        const Ref<Resource> parameter = sfx_make("SfxParameter");
        parameter->set("parameter_name", StringName(LEVEL_PARAMETER));
        parameter->set("default_value", 1.0);
        const Ref<Resource> bank = sfx_make("SfxBank");
        bank->set("parameters", sfx_array("SfxParameter", Array::make(parameter)));
        bank->set("events", sfx_array("SfxEvent", Array::make(event)));
        Node3D *player = Object::cast_to<Node3D>(ClassDBSingleton::get_singleton()->instantiate("SfxPlayer3D"));
        ERR_FAIL_NULL_V_MSG(player, nullptr, "gnd-sfx's SfxPlayer3D is needed to play a model's sounds");
        // heard as Godot attenuates a voice: inverse of the distance, exponential its square - linear has
        // no voice of its own and is heard as the inverse; the rolloff is the model's 1
        player->set(
                "attenuation_model", String(positional.get(DISTANCE_MODEL_KEY, String())) == EXPONENTIAL_MODEL
                                             ? AudioStreamPlayer3D::ATTENUATION_INVERSE_SQUARE_DISTANCE
                                             : AudioStreamPlayer3D::ATTENUATION_INVERSE_DISTANCE);
        player->set("unit_size", MAX(double(positional.get(REF_DISTANCE_KEY, DEFAULT_REF_DISTANCE)), MIN_DISTANCE));
        player->set(
                "max_distance",
                static_cast<int>(Math::ceil(double(positional.get(MAX_DISTANCE_KEY, DEFAULT_MAX_DISTANCE)))));
        player->set("bank", bank);
        return player;
    }

    PackedStringArray GltfAudioEmitters::_get_supported_extensions() {
        return PackedStringArray({EXTENSION});
    }

    Error
    GltfAudioEmitters::_import_preflight(const Ref<GLTFState> & /* p_state */, const PackedStringArray &p_extensions) {
        return p_extensions.has(EXTENSION) ? OK : ERR_SKIP;
    }

    Ref<AudioStream> GltfAudioEmitters::stream_of(const Ref<GLTFState> &p_state, const Dictionary &p_audio) {
        const String uri = String(p_audio.get(URI_KEY, String())).uri_decode();
        const bool ogg = String(p_audio.get(MIME_TYPE_KEY, String())) == OGG_MIME_TYPE ||
                         uri.get_extension().to_lower() == OGG_EXTENSION;
        PackedByteArray bytes;
        if (!uri.is_empty() && !uri.begins_with(DATA_URI)) {
            bytes = FileAccess::get_file_as_bytes(p_state->get_base_path().path_join(uri));
        } else if (p_audio.has(BUFFER_VIEW_KEY)) {
            const TypedArray<GLTFBufferView> views = p_state->get_buffer_views();
            const int index = p_audio[BUFFER_VIEW_KEY];
            if (index >= 0 && index < views.size()) {
                const Ref<GLTFBufferView> view = views[index];
                const TypedArray<PackedByteArray> buffers = p_state->get_buffers();
                if (view->get_buffer() >= 0 && view->get_buffer() < buffers.size()) {
                    const PackedByteArray buffer = buffers[view->get_buffer()];
                    bytes = buffer.slice(view->get_byte_offset(), view->get_byte_offset() + view->get_byte_length());
                }
            }
        }
        if (bytes.is_empty()) {
            return {};
        }
        if (ogg) {
            return AudioStreamOggVorbis::load_from_buffer(bytes);
        }
        return AudioStreamWAV::load_from_buffer(bytes);
    }

    Error GltfAudioEmitters::_import_node(
            const Ref<GLTFState> &p_state, const Ref<GLTFNode> & /* p_gltf_node */, const Dictionary &p_json,
            Node *p_node) {
        const Dictionary node_extension =
                Dictionary(p_json.get(EXTENSIONS_KEY, Dictionary())).get(EXTENSION, Dictionary());
        if (!node_extension.has(EMITTER_KEY)) {
            return OK;
        }
        const Dictionary root =
                Dictionary(p_state->get_json().get(EXTENSIONS_KEY, Dictionary())).get(EXTENSION, Dictionary());
        const Array emitters = root.get(EMITTERS_KEY, Array());
        const Array sources = root.get(SOURCES_KEY, Array());
        const Array audio = root.get(AUDIO_KEY, Array());
        const int emitter_index = node_extension[EMITTER_KEY];
        ERR_FAIL_INDEX_V(emitter_index, emitters.size(), ERR_INVALID_DATA);
        const Dictionary emitter = emitters[emitter_index];
        Array sounds = p_node->get_meta(SOUNDS_META, Array());
        for (const Variant &source_index: Array(emitter.get(SOURCES_KEY, Array()))) {
            const int index = source_index;
            ERR_CONTINUE(index < 0 || index >= sources.size());
            const Dictionary source = sources[index];
            const int audio_index = source.get(AUDIO_KEY, -1);
            ERR_CONTINUE(audio_index < 0 || audio_index >= audio.size());
            Dictionary sound;
            sound[SOUND_STREAM] = stream_of(p_state, audio[audio_index]);
            sound[SOUND_SOURCE] = source;
            sound[SOUND_EMITTER] = emitter;
            sounds.append(sound);
        }
        p_node->set_meta(SOUNDS_META, sounds);
        return OK;
    }
} // namespace godot
