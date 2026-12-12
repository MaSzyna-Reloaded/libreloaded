#include "ReloadedProviderRegistry.hpp"

#include "utils/ReloadedUri.hpp"

#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

namespace godot {
    ReloadedProviderRegistry::ReloadedProviderRegistry(const String &p_kind) : kind(p_kind) {}

    bool ReloadedProviderRegistry::provider_register(const StringName &p_name, const uint64_t p_provider_id) {
        MutexLock lock(mutex);
        ERR_FAIL_COND_V_MSG(
                providers.has(p_name), false, "A " + kind + " provider is registered already as \"" + p_name + "\"");
        const ObjectID id(p_provider_id);
        providers.insert(p_name, {id, Ref<RefCounted>(Object::cast_to<RefCounted>(ObjectDB::get_instance(id)))});
        return true;
    }

    bool ReloadedProviderRegistry::provider_unregister(const StringName &p_name, const uint64_t p_provider_id) {
        // let go after the lock (declared before it): the provider's going may reach the registry
        Ref<RefCounted> released;
        MutexLock lock(mutex);
        const Provider *provider = providers.getptr(p_name);
        if (provider == nullptr) {
            return false;
        }
        ERR_FAIL_COND_V_MSG(
                provider->id != ObjectID(p_provider_id), false,
                "The " + kind + " provider registered as \"" + p_name + "\" is another one - only it lets the name go");
        released = provider->held;
        providers.erase(p_name);
        return true;
    }

    uint64_t ReloadedProviderRegistry::provider_get(const StringName &p_name) const {
        MutexLock lock(mutex);
        const Provider *provider = providers.getptr(p_name);
        return provider != nullptr ? static_cast<uint64_t>(provider->id) : 0;
    }

    PackedStringArray ReloadedProviderRegistry::provider_get_list() const {
        MutexLock lock(mutex);
        PackedStringArray result;
        for (const KeyValue<StringName, Provider> &entry: providers) {
            result.push_back(entry.key);
        }
        return result;
    }

    Object *ReloadedProviderRegistry::provider_get_object(const StringName &p_name) const {
        return ObjectDB::get_instance(ObjectID(provider_get(p_name)));
    }

    Variant ReloadedProviderRegistry::provider_resolve(const String &p_uri, String &p_path) const {
        const String scheme = ReloadedUri::scheme(p_uri);
        Object *provider = nullptr;
        Ref<RefCounted> held;
        if (!scheme.is_empty()) {
            MutexLock lock(mutex);
            const Provider *found = providers.getptr(scheme);
            if (found != nullptr) {
                provider = ObjectDB::get_instance(found->id);
                held = found->held;
            }
        }
        if (provider == nullptr) {
            UtilityFunctions::push_warning(
                    "No " + kind + " provider of \"" + p_uri + "\"" +
                    " - a resource is named <scheme>://<path>, its scheme a registered provider's name");
            return Variant();
        }
        p_path = ReloadedUri::path(p_uri);
        return held.is_valid() ? Variant(held) : Variant(provider);
    }
} // namespace godot
