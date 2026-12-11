#include "ResourceCache.hpp"
#include "ResourceCacheServer.hpp"
#include "utils/ReloadedProjectSetting.hpp"

#include "game_data/GameDataServer.hpp"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/resource_loader.hpp>
#include <godot_cpp/classes/resource_saver.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace godot {
    /* Off, no cache is read or written - the GUT hooks switch it off, so a test never sees what a
     * previous run compiled (a stale scenery cache cost a day: FINDINGS.md, 2026-10-12) */
    constexpr const char *CACHE_ENABLED_SETTING = "reloaded/cache/enabled";
    constexpr bool CACHE_ENABLED_DEFAULT = true;

    Mutex ResourceCache::defaults_mutex;

    void ResourceCache::project_settings_register() {
        ReloadedProjectSetting::add(CACHE_ENABLED_SETTING, CACHE_ENABLED_DEFAULT, Variant::BOOL);
    }

    void ResourceCache::_bind_methods() {
        ClassDB::bind_static_method("ResourceCache", D_METHOD("create", "cache_dir"), &ResourceCache::create);
        ClassDB::bind_static_method(
                "ResourceCache", D_METHOD("resource_save", "resource", "path"), &ResourceCache::resource_save);
        ClassDB::bind_static_method("ResourceCache", D_METHOD("scene_pack", "root"), &ResourceCache::scene_pack);
        ClassDB::bind_method(D_METHOD("has", "path", "hash"), &ResourceCache::has, DEFVAL(""));
        ClassDB::bind_method(D_METHOD("cache_get", "path", "hash"), &ResourceCache::cache_get, DEFVAL(""));
        ClassDB::bind_method(D_METHOD("cache_set", "path", "resource", "hash"), &ResourceCache::cache_set, DEFVAL(""));
        ClassDB::bind_method(D_METHOD("remove", "path"), &ResourceCache::remove);
        ClassDB::bind_method(D_METHOD("get_file_path", "path"), &ResourceCache::get_file_path);
        ClassDB::bind_method(D_METHOD("clear"), &ResourceCache::clear);
        ClassDB::bind_method(D_METHOD("get_cache_dir"), &ResourceCache::get_cache_dir);

        ADD_PROPERTY(
                PropertyInfo(
                        Variant::STRING, "cache_dir", PROPERTY_HINT_NONE, "",
                        PROPERTY_USAGE_READ_ONLY | PROPERTY_USAGE_DEFAULT),
                "", "get_cache_dir");
    }

    Ref<ResourceCache> ResourceCache::create(const String &p_cache_dir) {
        Ref<ResourceCache> cache;
        cache.instantiate();
        cache->cache_dir = p_cache_dir;

        // Every cache follows the one "throw the caches away" request, so a new cache is covered
        // by "Clear cache" and by a build change without its owner having to remember it.
        GameDataServer *game_data = GameDataServer::get_instance();
        if (game_data != nullptr) {
            // No explicit disconnect: callable_mp reports this instance as the callable's object,
            // so the engine drops the connection when the instance dies.
            game_data->connect(
                    GameDataServer::cache_clear_requested_signal, callable_mp(cache.ptr(), &ResourceCache::clear));
        }
        return cache;
    }

    Error ResourceCache::resource_save(const Ref<Resource> &p_resource, const String &p_path) {
        MutexLock lock(defaults_mutex);
        return ResourceSaver::get_singleton()->save(p_resource, p_path);
    }

    Ref<PackedScene> ResourceCache::scene_pack(Node *p_root) {
        Ref<PackedScene> scene;
        scene.instantiate();
        MutexLock lock(defaults_mutex);
        if (scene->pack(p_root) != OK) {
            return nullptr;
        }
        return scene;
    }

    String ResourceCache::_get_cache_path(const String &p_path) const {
        ResourceCacheServer *server = ResourceCacheServer::get_instance();
        ERR_FAIL_NULL_V(server, String());
        return server->get_root().path_join(cache_dir).path_join(p_path);
    }

    String ResourceCache::_get_hash_path(const String &p_path) const {
        return _get_cache_path(p_path) + String(ResourceCacheServer::HASH_SUFFIX);
    }

    /* Before the entry is looked at: an entry used is never trimmed away under its reader */
    void ResourceCache::_mark_used(const String &p_key) const {
        ResourceCacheServer *server = ResourceCacheServer::get_instance();
        ERR_FAIL_NULL(server);
        server->entry_mark_used(cache_dir.path_join(p_key));
    }

    // read on every use: the caches are made before a hook or the editor could change the setting
    bool ResourceCache::_enabled() {
        return ProjectSettings::get_singleton()->get_setting(CACHE_ENABLED_SETTING);
    }

    bool ResourceCache::has(const String &p_path, const String &p_hash) const {
        if (!_enabled()) {
            return false;
        }
        _mark_used(ResourceCacheServer::entry_get_key(p_path));
        const String cache_path = _get_cache_path(p_path);
        if (!FileAccess::file_exists(cache_path)) {
            return false;
        }

        if (p_hash == "") {
            return true;
        }

        const String hash_path = _get_hash_path(p_path);
        const Ref<FileAccess> hash_file = FileAccess::open(hash_path, FileAccess::READ);
        if (hash_file.is_null()) {
            return false;
        }

        return hash_file->get_as_text() == p_hash;
    }

    Ref<Resource> ResourceCache::cache_get(const String &p_path, const String &p_hash) const {
        if (!_enabled()) {
            return nullptr;
        }
        _mark_used(ResourceCacheServer::entry_get_key(p_path));
        const String cache_path = _get_cache_path(p_path);
        if (!FileAccess::file_exists(cache_path)) {
            return nullptr;
        }

        if (p_hash != "") {
            const Ref<FileAccess> hash_file = FileAccess::open(_get_hash_path(p_path), FileAccess::READ);
            if (hash_file.is_null() || hash_file->get_as_text() != p_hash) {
                return nullptr;
            }
        }

        return ResourceLoader::get_singleton()->load(cache_path);
    }

    void ResourceCache::cache_set(const String &p_path, const Ref<Resource> &p_resource, const String &p_hash) const {
        if (!_enabled() || p_resource.is_null()) {
            return;
        }

        const String cache_path = _get_cache_path(p_path);
        const String hash_path = _get_hash_path(p_path);
        const String cache_dir = cache_path.get_base_dir();

        if (!DirAccess::dir_exists_absolute(cache_dir)) {
            DirAccess::make_dir_recursive_absolute(cache_dir);
        }

        const Error err = resource_save(p_resource, cache_path);
        if (err != OK) {
            UtilityFunctions::push_error("[ResourceCache] Failed to save cache: " + cache_path);
        } else {
            // the resource loaded from this path before stays in Godot's cache while it lives, and
            // cache_get() would hand it out again in place of what was just saved
            p_resource->take_over_path(cache_path);
            UtilityFunctions::print_verbose("[ResourceCache] Saved to disk: " + cache_path);
        }

        if (p_hash != "") {
            const Ref<FileAccess> hash_file = FileAccess::open(hash_path, FileAccess::WRITE);
            if (hash_file.is_null()) {
                UtilityFunctions::push_error("[ResourceCache] Failed to save cache hash: " + hash_path);
            } else {
                hash_file->store_string(p_hash);
            }
        } else if (FileAccess::file_exists(hash_path)) {
            DirAccess::remove_absolute(hash_path);
        }

        ResourceCacheServer *server = ResourceCacheServer::get_instance();
        ERR_FAIL_NULL(server);
        server->entry_written(cache_dir.path_join(p_path));
    }

    void ResourceCache::remove(const String &p_path) const {
        const String cache_path = _get_cache_path(p_path);
        const String hash_path = _get_hash_path(p_path);
        if (FileAccess::file_exists(cache_path)) {
            DirAccess::remove_absolute(cache_path);
        }
        if (FileAccess::file_exists(hash_path)) {
            DirAccess::remove_absolute(hash_path);
        }
    }

    // the files written there are read later, while the entry is in use
    String ResourceCache::get_file_path(const String &p_path) const {
        _mark_used(p_path);
        return _get_cache_path(p_path);
    }

    void ResourceCache::clear() {
        ResourceCacheServer *server = ResourceCacheServer::get_instance();
        ERR_FAIL_NULL(server);
        server->cache_clear(cache_dir);
    }

    void ResourceCache::clear_all() {
        ResourceCacheServer *server = ResourceCacheServer::get_instance();
        ERR_FAIL_NULL(server);
        server->cache_clear(String());
    }

    String ResourceCache::get_cache_dir() const {
        return cache_dir;
    }

} // namespace godot
