@tool
extends Node
class_name VehicleCatalogProvider

## A source of rolling stock (VehicleCatalogServer.provider_register()): it lists its vehicles and
## their liveries, shows a vehicle from its side, says what a vehicle is and what it looks like in
## the core's terms, and builds a vehicle of what a VehicleData says. A plugin's provider derives from
## this one and is made and registered by the plugin's ReloadedRuntimePlugin.

## The provider's vehicles, each of its category (VehicleInfo.category)
func vehicle_list() -> Array[VehicleInfo]:
    var none:Array[VehicleInfo] = []
    return none


## The provider's types of vehicle, each of its category and with its vehicles in every livery of
## the type, in the provider's order
func class_list() -> Array[VehicleClass]:
    var none:Array[VehicleClass] = []
    return none


## Those of [param vehicles] - the provider's own - that the player's search [param query] finds, in
## their order: those whose name or livery holds the query, in any case; every one for an empty query
func vehicle_search(vehicles:Array[VehicleData], query:String) -> Array[VehicleData]:
    var text:String = query.strip_edges().to_lower()
    # String.contains() finds no empty text in any name
    if not text:
        return vehicles.duplicate()
    return vehicles.filter(func(vehicle:VehicleData) -> bool:
        return vehicle.name.to_lower().contains(text) or vehicle.livery.to_lower().contains(text))


## The provider's own liveries of [param vehicle], one of its vehicle_list()
func livery_list(_vehicle:VehicleInfo) -> Array[VehicleLivery]:
    var none:Array[VehicleLivery] = []
    return none


## The formations [param vehicle], one of its vehicle_list(), runs in, each in the liveries of its
## vehicles; none for a vehicle that runs alone
func formation_list(_vehicle:VehicleInfo) -> Array[VehicleFormation]:
    var none:Array[VehicleFormation] = []
    return none


## [param vehicle] seen from its side, in its livery, as long as it is - what a list of vehicles shows;
## await it, as it may take frames to render; null for none
func vehicle_get_side_view(_vehicle:VehicleData) -> Texture2D:
    return null


## The width [px] of [param vehicle]'s side view between its couplers - where the next vehicle of a
## trainset starts; 0 for the side view's whole width
func vehicle_get_side_view_coupling_width(_vehicle:VehicleData) -> float:
    return 0.0


## What [param vehicle] is - its size, its top speed, its components: the core's VehicleController
## of it as the provider builds it, configured, not created (VehicleServer); null for none
func vehicle_get_description(_vehicle:VehicleData) -> VehicleController:
    return null


## What [param vehicle] looks like in its livery - its models and their skins: the core's
## VehicleAppearance of it; null for none
func vehicle_get_appearance(_vehicle:VehicleData) -> VehicleAppearance:
    return null


## A vehicle of [param vehicle], drawn in the world of the scene node [param scene_node_id]: its
## VehicleServer handle, given at once - the vehicle itself may be built later
func vehicle_create(_vehicle:VehicleData, _scene_node_id:int) -> RID:
    return RID()


## The vehicle goes, with everything the provider made for it
func vehicle_free(_vehicle:RID) -> void:
    pass


## The vehicle's sounds built anew of what it is described by now, the vehicle and its simulation
## left as they are - those not built yet built in their turn as before
func vehicle_sounds_rebuild(_vehicle:RID) -> void:
    pass


## What the vehicle was created from
func vehicle_get_data(_vehicle:RID) -> VehicleData:
    return null
