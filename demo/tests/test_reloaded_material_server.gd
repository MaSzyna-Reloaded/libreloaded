extends GutTest

## The materials the world names (ReloadedMaterialServer): a name is a URI, <scheme>://<path> (ReloadedUri), found by
## the ReloadedMaterialProvider registered as its scheme with its path - the provider's own material of it, the same
## instance each time; a name of no scheme, or of one no provider is registered as, has none - there is no default
## provider

const SCHEME:StringName = &"test"
const OTHER_SCHEME:StringName = &"other"
const SEPARATOR:String = "://"
const TEXTURE_SIZE:Vector2i = Vector2i(512, 256)
const TEXTURE_LENGTH:float = 4.0
## What the server answers of a texture's size and length it does not know
const NO_TEXTURE_SIZE:Vector2i = Vector2i.ZERO
const NO_TEXTURE_LENGTH:float = -1.0


## A provider delivering its materials by their paths, made as the provider is, its texture's size and length
class TestProvider extends ReloadedMaterialProvider:
    var asked:PackedStringArray = []
    var options:Dictionary = {}
    var materials:Dictionary[String, Material] = {}

    func _init(paths:PackedStringArray) -> void:
        for path:String in paths:
            var material:StandardMaterial3D = StandardMaterial3D.new()
            material.resource_name = path
            materials[path] = material

    func _material_get(path:String, material_options:Dictionary) -> Material:
        asked.append(path)
        options = material_options
        return materials.get(path)

    func _material_get_texture_size(_path:String) -> Vector2i:
        return TEXTURE_SIZE

    func _material_get_texture_length(_path:String) -> float:
        return TEXTURE_LENGTH


## A provider of materials alone: no texture size or length
class BareProvider extends ReloadedMaterialProvider:
    var materials:Dictionary[String, Material] = {}

    func _init(paths:PackedStringArray) -> void:
        for path:String in paths:
            var material:StandardMaterial3D = StandardMaterial3D.new()
            material.resource_name = path
            materials[path] = material

    func _material_get(path:String, _material_options:Dictionary) -> Material:
        return materials.get(path)


var _provider:TestProvider = null
var _other:BareProvider = null


func before_each() -> void:
    _provider = TestProvider.new(PackedStringArray(["concrete", "rail", "water", "a://b"]))
    _other = BareProvider.new(PackedStringArray(["buildings/pack/walls_0", "rail", "water"]))
    ReloadedMaterialServer.provider_register(SCHEME, _provider.get_instance_id())
    ReloadedMaterialServer.provider_register(OTHER_SCHEME, _other.get_instance_id())


func after_each() -> void:
    ReloadedMaterialServer.provider_unregister(SCHEME, _provider.get_instance_id())
    ReloadedMaterialServer.provider_unregister(OTHER_SCHEME, _other.get_instance_id())
    _provider = null
    _other = null


func test_a_uri_is_found_by_the_provider_of_its_scheme() -> void:
    var material:Material = ReloadedMaterialServer.material_get(SCHEME + SEPARATOR + "concrete",
            {ReloadedMaterialServer.OPTION_CULL_DISABLED: true})
    assert_eq(material, _provider.materials["concrete"], "the provider's material of the URI's path")
    assert_eq(_provider.asked, PackedStringArray(["concrete"]), "its provider asked")
    assert_true(bool(_provider.options.get(ReloadedMaterialServer.OPTION_CULL_DISABLED, false)), "the options handed on")


func test_one_instance_a_name() -> void:
    var uri:String = SCHEME + SEPARATOR + "rail"
    assert_same(ReloadedMaterialServer.material_get(uri), ReloadedMaterialServer.material_get(uri),
            "the same material each time it is asked for")


func test_the_scheme_ends_at_the_first_separator() -> void:
    var uri:String = OTHER_SCHEME + SEPARATOR + "buildings/pack/walls_0"
    assert_eq(ReloadedUri.scheme(uri), String(OTHER_SCHEME), "the scheme before the separator")
    assert_eq(ReloadedUri.path(uri), "buildings/pack/walls_0", "the rest of the URI is its path")
    assert_eq(ReloadedMaterialServer.material_get(uri), _other.materials["buildings/pack/walls_0"])
    var nested:Material = ReloadedMaterialServer.material_get(SCHEME + SEPARATOR + "a://b")
    assert_eq(nested, _provider.materials["a://b"], "a separator past the first is the path's")


func test_the_providers_registered() -> void:
    assert_eq(ReloadedMaterialServer.provider_get(SCHEME), _provider.get_instance_id(), "a provider by its ObjectID")
    assert_eq(ReloadedMaterialServer.provider_get(&"unknown"), 0, "none of a name not registered")
    assert_true(SCHEME in ReloadedMaterialServer.provider_get_list(), "listed by its name")


func test_a_name_is_one_providers_until_it_unregisters() -> void:
    var intruder:BareProvider = BareProvider.new(PackedStringArray(["rail"]))
    ReloadedMaterialServer.provider_register(SCHEME, intruder.get_instance_id())
    assert_engine_error("registered already", "another provider is refused the name")
    assert_eq(ReloadedMaterialServer.provider_get(SCHEME), _provider.get_instance_id(), "the name stays the first's")


func test_another_provider_cannot_let_a_name_go() -> void:
    var intruder:BareProvider = BareProvider.new(PackedStringArray(["rail"]))
    ReloadedMaterialServer.provider_unregister(SCHEME, intruder.get_instance_id())
    assert_engine_error("another one", "a foreign provider is refused the unregistration")
    assert_eq(ReloadedMaterialServer.provider_get(SCHEME), _provider.get_instance_id(), "the name stays its provider's")
    assert_eq(ReloadedMaterialServer.material_get(SCHEME + SEPARATOR + "rail"), _provider.materials["rail"],
            "its materials still found")


func test_a_name_of_no_scheme_has_no_material() -> void:
    assert_eq(ReloadedUri.scheme("concrete"), "", "no separator: no scheme")
    assert_null(ReloadedMaterialServer.material_get("concrete"), "a name of no scheme has no provider")
    assert_push_warning("concrete", "a name of no scheme is warned of")
    assert_eq(ReloadedUri.scheme(SEPARATOR + "concrete"), "", "an empty scheme is none")
    assert_null(ReloadedMaterialServer.material_get(SEPARATOR + "concrete"), "a name of an empty scheme has none")
    assert_null(ReloadedMaterialServer.material_get(String(SCHEME) + ":concrete"), "a scheme needs its separator")
    assert_true(_provider.asked.is_empty(), "no provider asked")


func test_an_unknown_scheme_has_no_material() -> void:
    var uri:String = "unknown" + SEPARATOR + "concrete"
    assert_null(ReloadedMaterialServer.material_get(uri), "a scheme not registered has none")
    assert_push_warning("unknown", "an unknown scheme is warned of")
    assert_false(ReloadedMaterialServer.material_get_weathered(uri))
    assert_eq(ReloadedMaterialServer.material_get_texture_size(uri), NO_TEXTURE_SIZE)
    assert_eq(ReloadedMaterialServer.material_get_texture_length(uri), NO_TEXTURE_LENGTH)


func test_texture_size_and_length_by_the_scheme() -> void:
    assert_eq(ReloadedMaterialServer.material_get_texture_size(SCHEME + SEPARATOR + "rail"), TEXTURE_SIZE)
    assert_eq(ReloadedMaterialServer.material_get_texture_length(SCHEME + SEPARATOR + "rail"), TEXTURE_LENGTH)
    assert_eq(ReloadedMaterialServer.material_get_texture_size(OTHER_SCHEME + SEPARATOR + "rail"), NO_TEXTURE_SIZE,
            "a provider of no texture size: none")
    assert_eq(ReloadedMaterialServer.material_get_texture_length(OTHER_SCHEME + SEPARATOR + "rail"), NO_TEXTURE_LENGTH,
            "a provider of no texture length: none")


func test_a_material_is_weathered_as_its_provider() -> void:
    _provider.weathered = true
    assert_true(ReloadedMaterialServer.material_get_weathered(SCHEME + SEPARATOR + "rail"),
            "a weathered provider's material lays the weather itself")
    assert_false(ReloadedMaterialServer.material_get_weathered(OTHER_SCHEME + SEPARATOR + "rail"),
            "another's does not")


func test_an_unregistered_provider_finds_nothing() -> void:
    ReloadedMaterialServer.provider_unregister(OTHER_SCHEME, _other.get_instance_id())
    assert_null(ReloadedMaterialServer.material_get(OTHER_SCHEME + SEPARATOR + "water"), "its URIs have no material")
    assert_not_null(ReloadedMaterialServer.material_get(SCHEME + SEPARATOR + "water"), "the other still finds its own")
