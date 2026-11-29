extends GutTest

## VehicleCatalogServer: the providers' vehicles and types of vehicle of the categories they name, a
## category's name in the player's language, a vehicle built, freed and read by its own provider, the
## player's search by each vehicle's provider, the liveries - the provider's and the player's, which
## the catalogue keeps - and the formations a vehicle runs in

const PROVIDER:StringName = &"test_catalog"
const OTHER_PROVIDER:StringName = &"test_catalog_other"
const LIVERIES_DIRECTORY:String = "user://test_vehicle_catalog_liveries"
const VEHICLE:String = "test/wagon"
const PROVIDER_LIVERY:String = "red"
const PLAYER_LIVERY:String = "mine"
## The test provider's type of its vehicle and the name of its vehicle in its livery
const MANUFACTURER_DESIGNATION:String = "Wagon-1a"
const DESIGNATIONS:PackedStringArray = ["Fals", "Falns"]
const VEHICLE_NAME:String = "Red wagon"
## The test providers' categories, and the names of the first
const CATEGORY:String = "freight_cars"
const OTHER_CATEGORY:String = "passenger_cars"
const CATEGORY_LANG:Dictionary[String, String] = {
    "en": "Freight cars", "pt": "Vagões", "pt_BR": "Vagões de carga",
}
## The vehicle the test provider's vehicle runs coupled with
const FORMED_VEHICLE:String = "test/wagon_b"
## The side view the test provider shows of its vehicle, and its width between the couplers [px]
const SIDE_VIEW:Texture2D = preload("res://icon.svg")
const COUPLING_WIDTH:float = 120.0


## Vehicles of one category, liveries of its own, and the vehicles it made
class TestProvider extends VehicleCatalogProvider:
    var category:String = CATEGORY
    var vehicle_name:String = VEHICLE
    var made:Dictionary[RID, VehicleData] = {}
    var freed:Array[RID] = []
    var sounding:Array[RID] = []

    func vehicle_list() -> Array[VehicleInfo]:
        var info:VehicleInfo = VehicleInfo.new()
        info.vehicle_provider = name
        info.vehicle = vehicle_name
        info.category = category
        info.category_lang = CATEGORY_LANG
        var vehicles:Array[VehicleInfo] = [info]
        return vehicles

    func class_list() -> Array[VehicleClass]:
        var vehicle_class:VehicleClass = VehicleClass.new()
        vehicle_class.vehicle_provider = name
        vehicle_class.manufacturer_designation = MANUFACTURER_DESIGNATION
        vehicle_class.designations = DESIGNATIONS
        vehicle_class.category = category
        vehicle_class.category_lang = CATEGORY_LANG
        vehicle_class.vehicles.append(vehicle_of(PROVIDER_LIVERY))
        var classes:Array[VehicleClass] = [vehicle_class]
        return classes

    ## Its vehicle in [param livery], named for the player
    func vehicle_of(livery:String) -> VehicleData:
        var vehicle:VehicleData = VehicleData.new()
        vehicle.vehicle_provider = name
        vehicle.vehicle = vehicle_name
        vehicle.livery = livery
        vehicle.name = VEHICLE_NAME
        return vehicle

    func livery_list(_vehicle:VehicleInfo) -> Array[VehicleLivery]:
        var livery:VehicleLivery = VehicleLivery.new()
        livery.name = PROVIDER_LIVERY
        var liveries:Array[VehicleLivery] = [livery]
        return liveries

    func formation_list(vehicle:VehicleInfo) -> Array[VehicleFormation]:
        var formations:Array[VehicleFormation] = []
        if not vehicle.vehicle == vehicle_name:
            return formations
        var formation:VehicleFormation = VehicleFormation.new()
        for formed:String in [vehicle_name, FORMED_VEHICLE]:
            var data:VehicleData = VehicleData.new()
            data.vehicle_provider = name
            data.vehicle = formed
            data.livery = PROVIDER_LIVERY
            formation.vehicles.append(data)
        formations.append(formation)
        return formations

    func vehicle_create(vehicle:VehicleData, _scene_node_id:int) -> RID:
        var vehicle_rid:RID = rid_from_int64(made.size() + 1)
        made[vehicle_rid] = vehicle
        return vehicle_rid

    func vehicle_free(vehicle:RID) -> void:
        freed.append(vehicle)

    func vehicle_sounds_rebuild(vehicle:RID) -> void:
        sounding.append(vehicle)

    func vehicle_get_data(vehicle:RID) -> VehicleData:
        return made.get(vehicle)

    func vehicle_get_side_view(vehicle:VehicleData) -> Texture2D:
        return SIDE_VIEW if vehicle.vehicle == vehicle_name else null

    func vehicle_get_side_view_coupling_width(_vehicle:VehicleData) -> float:
        return COUPLING_WIDTH


var _provider:TestProvider
var _other:TestProvider
var _previous_liveries_directory:Variant
var _previous_provider:Variant
var _previous_locale:String


func before_each() -> void:
    _previous_liveries_directory = ProjectSettings.get_setting(VehicleCatalogServer.LIVERIES_DIRECTORY_SETTING)
    _previous_provider = ProjectSettings.get_setting(VehicleCatalogServer.PROVIDER_SETTING)
    _previous_locale = TranslationServer.get_locale()
    ProjectSettings.set_setting(VehicleCatalogServer.LIVERIES_DIRECTORY_SETTING, LIVERIES_DIRECTORY)
    _provider = TestProvider.new()
    _provider.name = PROVIDER
    _other = TestProvider.new()
    _other.name = OTHER_PROVIDER
    _other.category = OTHER_CATEGORY
    VehicleCatalogServer.provider_register(PROVIDER, _provider.get_instance_id())
    VehicleCatalogServer.provider_register(OTHER_PROVIDER, _other.get_instance_id())


func after_each() -> void:
    VehicleCatalogServer.provider_unregister(PROVIDER)
    VehicleCatalogServer.provider_unregister(OTHER_PROVIDER)
    _provider.free()
    _other.free()
    var directory:String = LIVERIES_DIRECTORY.path_join(PROVIDER).path_join(VEHICLE)
    for file:String in DirAccess.get_files_at(directory):
        DirAccess.remove_absolute(directory.path_join(file))
    ProjectSettings.set_setting(VehicleCatalogServer.LIVERIES_DIRECTORY_SETTING, _previous_liveries_directory)
    ProjectSettings.set_setting(VehicleCatalogServer.PROVIDER_SETTING, _previous_provider)
    TranslationServer.set_locale(_previous_locale)


## The test provider's vehicle, among the vehicles of every provider registered
func _vehicle_info() -> VehicleInfo:
    return VehicleCatalogServer.vehicle_list().filter(
            func(info:VehicleInfo) -> bool: return info.vehicle_provider == PROVIDER)[0]


func _player_livery(livery_name:String, base:String) -> VehicleLivery:
    var livery:VehicleLivery = VehicleLivery.new()
    livery.name = livery_name
    livery.base = base
    return livery


func test_lists_the_vehicles_of_every_provider_of_its_category() -> void:
    var vehicles:Array[VehicleInfo] = VehicleCatalogServer.vehicle_list()
    var own:Array[VehicleInfo] = vehicles.filter(
            func(info:VehicleInfo) -> bool: return info.vehicle_provider == PROVIDER)
    var other:Array[VehicleInfo] = vehicles.filter(
            func(info:VehicleInfo) -> bool: return info.vehicle_provider == OTHER_PROVIDER)

    assert_eq(own.size(), 1)
    assert_eq(own[0].category, CATEGORY)
    assert_eq(other.size(), 1)
    assert_eq(other[0].category, OTHER_CATEGORY)


func test_lists_the_types_of_vehicle_of_every_provider_of_its_category() -> void:
    var classes:Array[VehicleClass] = VehicleCatalogServer.class_list()
    var own:Array[VehicleClass] = classes.filter(
            func(vehicle_class:VehicleClass) -> bool: return vehicle_class.vehicle_provider == PROVIDER)
    var other:Array[VehicleClass] = classes.filter(
            func(vehicle_class:VehicleClass) -> bool: return vehicle_class.vehicle_provider == OTHER_PROVIDER)

    assert_eq(own.size(), 1)
    assert_eq(own[0].category, CATEGORY)
    assert_eq(own[0].manufacturer_designation, MANUFACTURER_DESIGNATION)
    assert_eq(own[0].designations, DESIGNATIONS)
    assert_eq(own[0].vehicles.size(), 1)
    assert_eq(own[0].vehicles[0].livery, PROVIDER_LIVERY)
    assert_eq(other.size(), 1)
    assert_eq(other[0].category, OTHER_CATEGORY)


func test_names_a_category_in_the_players_locale_then_its_language_then_english() -> void:
    var info:VehicleInfo = _vehicle_info()

    TranslationServer.set_locale("pt_BR")
    assert_eq(info.category_name(), CATEGORY_LANG["pt_BR"], "the locale's own name")
    TranslationServer.set_locale("pt_PT")
    assert_eq(info.category_name(), CATEGORY_LANG["pt"], "the language's name")
    TranslationServer.set_locale("pl")
    assert_eq(info.category_name(), CATEGORY_LANG["en"], "English without one")
    var no_names:Dictionary[String, String] = {}
    info.category_lang = no_names
    assert_eq(info.category_name(), CATEGORY, "the category itself without any name")


func test_a_search_keeps_the_vehicles_whose_name_or_livery_holds_it_in_their_order() -> void:
    var red:VehicleData = _provider.vehicle_of(PROVIDER_LIVERY)
    var mine:VehicleData = _other.vehicle_of(PLAYER_LIVERY)
    var lost:VehicleData = _provider.vehicle_of(PLAYER_LIVERY)
    lost.vehicle_provider = &"no_such_provider"
    var vehicles:Array[VehicleData] = [red, mine, lost]

    assert_eq(VehicleCatalogServer.vehicle_search(vehicles, ""), [red, mine] as Array[VehicleData],
            "every vehicle for no query, none of a provider not there")
    assert_eq(VehicleCatalogServer.vehicle_search(vehicles, "MINE"), [mine] as Array[VehicleData], "by its livery")
    assert_eq(VehicleCatalogServer.vehicle_search(vehicles, "red wag"), [red, mine] as Array[VehicleData],
            "by its name")
    assert_eq(VehicleCatalogServer.vehicle_search(vehicles, "blue"), [] as Array[VehicleData])


func test_a_vehicle_is_built_freed_and_read_by_its_own_provider() -> void:
    var data:VehicleData = VehicleData.new()
    data.vehicle_provider = OTHER_PROVIDER
    data.vehicle = VEHICLE

    var vehicle:RID = VehicleCatalogServer.vehicle_create(data, 0)

    assert_eq(_other.made.get(vehicle), data)
    assert_false(_provider.made.has(vehicle))
    assert_eq(VehicleCatalogServer.vehicle_get_data(vehicle), data)
    VehicleCatalogServer.vehicle_sounds_rebuild(vehicle)
    assert_eq(_other.sounding, [vehicle] as Array[RID], "its sounds built anew by its own provider")
    assert_eq(_provider.sounding, [] as Array[RID])
    VehicleCatalogServer.vehicle_free(vehicle)
    assert_eq(_other.freed, [vehicle] as Array[RID])


func test_a_vehicle_of_no_provider_is_the_default_ones() -> void:
    ProjectSettings.set_setting(VehicleCatalogServer.PROVIDER_SETTING, String(PROVIDER))
    var data:VehicleData = VehicleData.new()

    var vehicle:RID = VehicleCatalogServer.vehicle_create(data, 0)

    assert_eq(_provider.made.get(vehicle), data)


func test_a_players_livery_is_kept_after_the_providers_and_removed() -> void:
    var vehicle:VehicleInfo = _vehicle_info()
    watch_signals(VehicleCatalogServer)

    assert_eq(VehicleCatalogServer.livery_add(vehicle, _player_livery(PLAYER_LIVERY, PROVIDER_LIVERY)), OK)
    var names:Array[String] = []
    for livery:VehicleLivery in VehicleCatalogServer.livery_list(vehicle):
        names.append(livery.name)
    assert_eq(names, [PROVIDER_LIVERY, PLAYER_LIVERY] as Array[String])
    assert_eq(VehicleCatalogServer.livery_get(vehicle, PLAYER_LIVERY).base, PROVIDER_LIVERY)
    assert_signal_emit_count(VehicleCatalogServer, "livery_list_changed", 1)

    assert_eq(VehicleCatalogServer.livery_remove(vehicle, PLAYER_LIVERY), OK)
    assert_null(VehicleCatalogServer.livery_get(vehicle, PLAYER_LIVERY))
    assert_signal_emit_count(VehicleCatalogServer, "livery_list_changed", 2)


func test_a_providers_livery_is_not_the_players_to_replace_or_remove() -> void:
    var vehicle:VehicleInfo = _vehicle_info()

    assert_eq(VehicleCatalogServer.livery_add(vehicle, _player_livery(PROVIDER_LIVERY, PROVIDER_LIVERY)), ERR_ALREADY_EXISTS)
    assert_push_error("is a livery of")
    assert_eq(VehicleCatalogServer.livery_remove(vehicle, PROVIDER_LIVERY), ERR_DOES_NOT_EXIST)
    assert_not_null(VehicleCatalogServer.livery_get(vehicle, PROVIDER_LIVERY))


func test_a_players_livery_is_made_on_one_of_the_providers() -> void:
    var vehicle:VehicleInfo = _vehicle_info()

    assert_eq(VehicleCatalogServer.livery_add(vehicle, _player_livery(PLAYER_LIVERY, "")), ERR_INVALID_PARAMETER)
    assert_push_error("is made on one of the provider's")
    assert_null(VehicleCatalogServer.livery_get(vehicle, PLAYER_LIVERY))


func test_a_vehicles_side_view_is_its_providers() -> void:
    var data:VehicleData = VehicleData.new()
    data.vehicle_provider = PROVIDER
    data.vehicle = VEHICLE

    assert_eq(await VehicleCatalogServer.vehicle_get_side_view(data), SIDE_VIEW)
    assert_eq(VehicleCatalogServer.vehicle_get_side_view_coupling_width(data), COUPLING_WIDTH)
    data.vehicle_provider = &"no_such_provider"
    assert_null(await VehicleCatalogServer.vehicle_get_side_view(data), "none of a provider not there")


func test_a_vehicles_formations_are_its_providers() -> void:
    var vehicle:VehicleInfo = _vehicle_info()

    var formations:Array[VehicleFormation] = VehicleCatalogServer.formation_list(vehicle)

    assert_eq(formations.size(), 1)
    assert_eq(formations[0].vehicles.map(func(data:VehicleData) -> String: return data.vehicle),
            [VEHICLE, FORMED_VEHICLE])
    assert_eq(formations[0].vehicles[1].livery, PROVIDER_LIVERY)
    vehicle.vehicle_provider = &"no_such_provider"
    assert_eq(VehicleCatalogServer.formation_list(vehicle).size(), 0, "none of a provider not there")
