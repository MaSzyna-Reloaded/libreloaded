#include "SceneryDecalRenderingServer.hpp"

#include "scenery/SceneryStreamingServer.hpp"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace godot {
    const char *SceneryDecalRenderingServer::decal_built_signal = "decal_built";
    const char *SceneryDecalRenderingServer::decal_cleared_signal = "decal_cleared";

    void SceneryDecalRenderingServer::_bind_methods() {
        BIND_CONSTANT(RECEIVER_LAYER);
        ClassDB::bind_method(D_METHOD("decal_create", "data", "scenario"), &SceneryDecalRenderingServer::decal_create);
        ClassDB::bind_method(D_METHOD("decal_set_data", "decal", "data"), &SceneryDecalRenderingServer::decal_set_data);
        ClassDB::bind_method(
                D_METHOD("decal_set_scenario", "decal", "scenario"), &SceneryDecalRenderingServer::decal_set_scenario);
        ClassDB::bind_method(D_METHOD("decal_free", "decal"), &SceneryDecalRenderingServer::decal_free);
        ClassDB::bind_method(D_METHOD("stamp_set", "stamp", "texture"), &SceneryDecalRenderingServer::stamp_set);
        ClassDB::bind_method(D_METHOD("stamp_free", "stamp"), &SceneryDecalRenderingServer::stamp_free);
        ADD_SIGNAL(MethodInfo(decal_built_signal, PropertyInfo(Variant::RID, "decal")));
        ADD_SIGNAL(MethodInfo(decal_cleared_signal, PropertyInfo(Variant::RID, "decal")));
    }

    SceneryDecalRenderingServer::SceneryDecalRenderingServer() {
        singleton = this;
        SceneryStreamingServer *streaming = SceneryStreamingServer::get_instance();
        ERR_FAIL_NULL(streaming);
        // the owner lives as long as the streaming does
        stream_owner = streaming->owner_create(
                "decals", Callable(), callable_mp(this, &SceneryDecalRenderingServer::_stream_build),
                callable_mp(this, &SceneryDecalRenderingServer::_stream_clear));
    }

    SceneryDecalRenderingServer::~SceneryDecalRenderingServer() {
        RenderingServer *rendering = RenderingServer::get_singleton();
        for (KeyValue<RID, DecalPlacement> &item: placements) {
            if (rendering != nullptr) {
                if (item.value.instance.is_valid()) {
                    rendering->free_rid(item.value.instance);
                }
                if (item.value.base.is_valid()) {
                    rendering->free_rid(item.value.base);
                }
            }
        }
        singleton = nullptr;
    }

    RID SceneryDecalRenderingServer::decal_create(const Ref<DecalData> &p_data, const RID &p_scenario) {
        ERR_FAIL_COND_V(p_data.is_null(), RID());
        SceneryStreamingServer *streaming = SceneryStreamingServer::get_instance();
        ERR_FAIL_NULL_V(streaming, RID());
        const RID rid = UtilityFunctions::rid_from_int64(UtilityFunctions::rid_allocate_id());
        DecalPlacement placement;
        placement.data = p_data;
        placement.scenario = p_scenario;
        placements.insert(rid, placement);
        placements[rid].stream_rid = streaming->stream_register(
                stream_owner, rid, p_data->get_position(), static_cast<float>(p_data->get_range_max()));
        return rid;
    }

    void SceneryDecalRenderingServer::decal_set_data(const RID &p_decal, const Ref<DecalData> &p_data) {
        DecalPlacement *placement = placements.getptr(p_decal);
        ERR_FAIL_NULL(placement);
        ERR_FAIL_COND(p_data.is_null());
        SceneryStreamingServer *streaming = SceneryStreamingServer::get_instance();
        ERR_FAIL_NULL(streaming);
        // the same chunk and range: the registration stays, and a decal in view is drawn again in place - a decal moved
        // every frame (the stamp tool's preview) is then not queued again each time, which kept it from ever building
        if (streaming->streaming_get_chunk(placement->data->get_position()) ==
                    streaming->streaming_get_chunk(p_data->get_position()) &&
            Math::is_equal_approx(placement->data->get_range_max(), p_data->get_range_max())) {
            placement->data = p_data;
            if (placement->instance.is_valid()) {
                _clear(p_decal, *placement);
                _build(p_decal, *placement);
            }
            return;
        }
        // registered again: it stands where its new data says, and is drawn again if it is in view
        streaming->stream_free(placement->stream_rid);
        _clear(p_decal, *placement);
        placement->data = p_data;
        placement->stream_rid = streaming->stream_register(
                stream_owner, p_decal, p_data->get_position(), static_cast<float>(p_data->get_range_max()));
    }

    void SceneryDecalRenderingServer::decal_set_scenario(const RID &p_decal, const RID &p_scenario) {
        DecalPlacement *placement = placements.getptr(p_decal);
        ERR_FAIL_NULL(placement);
        placement->scenario = p_scenario;
        if (placement->instance.is_valid()) {
            RenderingServer::get_singleton()->instance_set_scenario(placement->instance, p_scenario);
        }
    }

    void SceneryDecalRenderingServer::decal_free(const RID &p_decal) {
        DecalPlacement *placement = placements.getptr(p_decal);
        ERR_FAIL_NULL(placement);
        if (SceneryStreamingServer *streaming = SceneryStreamingServer::get_instance(); streaming != nullptr) {
            streaming->stream_free(placement->stream_rid);
        }
        _clear(p_decal, *placement);
        placements.erase(p_decal);
    }

    void SceneryDecalRenderingServer::stamp_set(const StringName &p_stamp, const Ref<Texture2D> &p_texture) {
        ERR_FAIL_COND(p_texture.is_null());
        stamps[p_stamp] = p_texture;
        // the decals of the stamp in view are drawn with the picture now pinned, the new one included
        for (KeyValue<RID, DecalPlacement> &item: placements) {
            if (item.value.data->get_stamp() == p_stamp && (item.value.instance.is_valid() || item.value.waiting)) {
                _clear(item.key, item.value);
                _build(item.key, item.value);
            }
        }
    }

    void SceneryDecalRenderingServer::stamp_free(const StringName &p_stamp) {
        stamps.erase(p_stamp);
        for (KeyValue<RID, DecalPlacement> &item: placements) {
            if (item.value.data->get_stamp() == p_stamp && item.value.instance.is_valid()) {
                _clear(item.key, item.value);
                item.value.waiting = true;
            }
        }
    }

    void SceneryDecalRenderingServer::_build(const RID &p_decal, DecalPlacement &p_placement) {
        const Ref<Texture2D> *texture = stamps.getptr(p_placement.data->get_stamp());
        if (texture == nullptr) {
            p_placement.waiting = true;
            return;
        }
        p_placement.waiting = false;
        const DecalData &data = **p_placement.data;
        RenderingServer *rendering = RenderingServer::get_singleton();
        p_placement.base = rendering->decal_create();
        rendering->decal_set_texture(p_placement.base, RenderingServer::DECAL_TEXTURE_ALBEDO, (*texture)->get_rid());
        rendering->decal_set_size(p_placement.base, data.get_size());
        rendering->decal_set_modulate(p_placement.base, data.get_modulate());
        rendering->decal_set_albedo_mix(p_placement.base, data.get_albedo_mix());
        rendering->decal_set_normal_fade(p_placement.base, data.get_normal_fade());
        rendering->decal_set_fade(p_placement.base, data.get_upper_fade(), data.get_lower_fade());
        const float range_end = static_cast<float>(data.get_range_max());
        rendering->decal_set_distance_fade(
                p_placement.base, true, range_end - DISTANCE_FADE_LENGTH, DISTANCE_FADE_LENGTH);
        rendering->decal_set_cull_mask(p_placement.base, RECEIVER_LAYER);
        p_placement.instance = rendering->instance_create2(p_placement.base, p_placement.scenario);
        rendering->instance_set_transform(
                p_placement.instance, Transform3D(Basis::from_euler(data.get_rotation()), data.get_position()));
        emit_signal(decal_built_signal, p_decal);
    }

    void SceneryDecalRenderingServer::_clear(const RID &p_decal, DecalPlacement &p_placement) {
        p_placement.waiting = false;
        if (!p_placement.instance.is_valid()) {
            return;
        }
        RenderingServer *rendering = RenderingServer::get_singleton();
        rendering->free_rid(p_placement.instance);
        rendering->free_rid(p_placement.base);
        p_placement.instance = RID();
        p_placement.base = RID();
        emit_signal(decal_cleared_signal, p_decal);
    }

    void SceneryDecalRenderingServer::_stream_build(const RID &p_decal, const Variant & /*p_preloaded*/) {
        DecalPlacement *placement = placements.getptr(p_decal);
        if (placement == nullptr || placement->instance.is_valid()) {
            return;
        }
        _build(p_decal, *placement);
    }

    void SceneryDecalRenderingServer::_stream_clear(const RID &p_decal) {
        DecalPlacement *placement = placements.getptr(p_decal);
        if (placement == nullptr) {
            return;
        }
        _clear(p_decal, *placement);
    }
} // namespace godot
