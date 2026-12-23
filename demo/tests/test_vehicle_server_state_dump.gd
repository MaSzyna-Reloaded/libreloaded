extends GutTest

## VehicleServer.vehicle_dump_state(): a copy of the cached dump for every reader, never the cache
## itself (MaSzyna-Reloaded/libreloaded#154)

var _vehicles:Array[RID] = []
var _controllers:Array[RID] = []


func after_each() -> void:
    for vehicle:RID in _vehicles:
        VehicleServer.vehicle_free(vehicle)
    _vehicles.clear()
    for controller:RID in _controllers:
        VehicleServer.controller_free(controller)
    _controllers.clear()


func _vehicle() -> RID:
    var vehicle:RID = VehicleServer.vehicle_create()
    var controller:RID = VehicleServer.controller_create()
    _vehicles.append(vehicle)
    _controllers.append(controller)
    RoadVehicleServer.vehicle_attach(vehicle)
    VehicleServer.controller_configure(controller, RoadVehicleController.new())
    VehicleServer.vehicle_bind_controller(vehicle, controller)
    return vehicle


func test_each_read_gets_a_dictionary_of_its_own() -> void:
    var vehicle:RID = _vehicle()

    var first:Dictionary = VehicleServer.vehicle_dump_state(vehicle)
    var second:Dictionary = VehicleServer.vehicle_dump_state(vehicle)

    assert_false(first.is_empty(), "the vehicle publishes its state")
    assert_false(is_same(first, second), "two reads share no dictionary")
    assert_eq(first, second, "an unchanged state reads the same")


func test_a_reader_changing_its_copy_leaves_the_next_read_as_it_was() -> void:
    var vehicle:RID = _vehicle()

    var first:Dictionary = VehicleServer.vehicle_dump_state(vehicle)
    first["written_by_a_reader"] = true
    first.erase(first.keys()[0])

    var second:Dictionary = VehicleServer.vehicle_dump_state(vehicle)
    assert_false(second.has("written_by_a_reader"))
    assert_eq(second.size(), first.size(), "the erased key is still in the cache")


func test_one_value_reads_as_the_dump_has_it() -> void:
    var vehicle:RID = _vehicle()
    var dump:Dictionary = VehicleServer.vehicle_dump_state(vehicle)
    var key:String = dump.keys()[0]

    assert_eq(VehicleServer.vehicle_get_state_value(vehicle, key), dump[key])
    assert_eq(VehicleServer.vehicle_get_state_value(vehicle, "no_such_key", 42), 42, "a missing key reads its default")
    assert_eq(VehicleServer.vehicle_get_state_value(RID(), key, 7), 7, "no vehicle reads the default")


func test_a_reader_changing_a_container_value_leaves_the_cache_as_it_was() -> void:
    var vehicle:RID = _vehicle()
    var dump:Dictionary = VehicleServer.vehicle_dump_state(vehicle)
    var key:String = ""
    for candidate:String in dump:
        if dump[candidate] is Array or dump[candidate] is Dictionary:
            key = candidate
            break
    if key.is_empty():
        pass_test("the vehicle publishes no container value")
        return

    var value:Variant = VehicleServer.vehicle_get_state_value(vehicle, key)
    if value is Array:
        value.append("written_by_a_reader")
    else:
        value["written_by_a_reader"] = true

    assert_eq(VehicleServer.vehicle_dump_state(vehicle)[key], dump[key])
