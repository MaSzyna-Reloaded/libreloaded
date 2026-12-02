#pragma once

#include <godot_cpp/classes/audio_stream.hpp>
#include <godot_cpp/classes/gltf_document_extension.hpp>
#include <godot_cpp/classes/gltf_node.hpp>
#include <godot_cpp/classes/gltf_state.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/node3d.hpp>

namespace godot {
    /* A glTF model's sounds (KHR_audio_emitter), which Godot reads none of, played by gnd-sfx as the
     * game plays every sound: each source of a node's emitter kept on the node (SOUNDS_META: its stream
     * of its audio's file beside the glTF - its uri, of the state's base path - or of its buffer view, OGG
     * Vorbis or WAV, its source and its emitter), played by an SfxPlayer3D the model's renderer makes of
     * it as it builds the model (player_make(): a bank of one event, SOUND_EVENT, looped as its source
     * says, as loud as its source's and its emitter's gain times its channel's level, LEVEL_PARAMETER,
     * heard by the emitter's distance model as the player's voices attenuate) - a scene packed keeping no
     * player of gnd-sfx's. When it plays is its channel's owner's to say: the renderer starts and stops
     * its event by the node's sound_control (SceneModelRenderingBackend).
     * Registered with GLTFDocument as the library starts, like GltfLightUnits. */
    class GltfAudioEmitters : public GLTFDocumentExtension {
            GDCLASS(GltfAudioEmitters, GLTFDocumentExtension)

            static Ref<AudioStream> stream_of(const Ref<GLTFState> &p_state, const Dictionary &p_audio);

        protected:
            static void _bind_methods();

        public:
            static constexpr const char *EXTENSION = "KHR_audio_emitter";
            /// A node's sounds: an Array of Dictionary of their stream, source and emitter; the name of a
            /// sound's player under it, and of its event
            static constexpr const char *SOUNDS_META = "sounds";
            static constexpr const char *SOUND_STREAM = "stream";
            static constexpr const char *SOUND_SOURCE = "source";
            static constexpr const char *SOUND_EMITTER = "emitter";
            /// Whether a sound's source loops (the extension's source's key)
            static constexpr const char *SOURCE_LOOP_KEY = "loop";
            static constexpr const char *SOUND_NODE_NAME = "Sound";
            static constexpr const char *SOUND_EVENT = "sound";
            /// The parameter a sound's player reads its channel's level of, its gain times it
            static constexpr const char *LEVEL_PARAMETER = "level";
            /// The extension's default values
            static constexpr double DEFAULT_GAIN = 1.0;
            static constexpr const char *DEFAULT_DISTANCE_MODEL = "inverse";
            static constexpr double DEFAULT_REF_DISTANCE = 1.0;
            static constexpr double DEFAULT_MAX_DISTANCE = 10000.0;

            /// A player of a sound of `p_stream`, `p_source` and `p_emitter` (the extension's objects):
            /// refDistance its voices' unit size, maxDistance their farthest, inverse and exponential their
            /// inverse and inverse square attenuation
            static Node3D *
            player_make(const Ref<AudioStream> &p_stream, const Dictionary &p_source, const Dictionary &p_emitter);

            PackedStringArray _get_supported_extensions() override;
            Error _import_preflight(const Ref<GLTFState> &p_state, const PackedStringArray &p_extensions) override;
            Error _import_node(
                    const Ref<GLTFState> &p_state, const Ref<GLTFNode> &p_gltf_node, const Dictionary &p_json,
                    Node *p_node) override;
    };
} // namespace godot
