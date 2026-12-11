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
