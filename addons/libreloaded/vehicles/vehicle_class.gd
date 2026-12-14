@tool
extends RefCounted
class_name VehicleClass

## A type of vehicle as its manufacturer designates it and as carriers number it, with the vehicles of
## the catalogue in each livery of that type (VehicleCatalogServer.class_list()): what the vehicles
## are grouped by for the player to choose from. A livery is of one class.

## The name of the provider the class is the one of (VehicleCatalogServer.provider_register())
var vehicle_provider:StringName = &""
## What the manufacturer designates the type as ("6D"), as its provider writes it
var manufacturer_designation:String = ""
## What carriers number the type as ("SM42"); empty when none is known
var designations:PackedStringArray = []
var category:VehicleInfo.VehicleCategory = VehicleInfo.VehicleCategory.OTHER
## A vehicle in each livery of the class, made by its provider - as a trainset takes it - and named
## for the player to read
var vehicles:Array[VehicleData] = []
