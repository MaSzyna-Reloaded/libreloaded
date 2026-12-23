@tool
extends RefCounted
class_name VehicleInfo

## A vehicle as the catalogue lists it (VehicleCatalogServer.vehicle_list()): whose it is, by what
## name its provider finds it, its title and its category. Its liveries are the catalogue's
## (VehicleCatalogServer.livery_list()). A category only describes: its provider names it and its
## names in the player's languages, and nothing is decided by it.

## The language a category is named in for a player whose own language it has no name in
const CATEGORY_FALLBACK_LANGUAGE:String = "en"

## The name of the provider the vehicle is the one of (VehicleCatalogServer.provider_register())
var vehicle_provider:StringName = &""
## What the provider finds the vehicle by (VehicleData.vehicle)
var vehicle:String = ""
## For the player to read; empty shows the vehicle's name
var title:String = ""
## What kind of vehicle it is, as its provider says - the provider's own id ("electric_locos")
var category:String = ""
## The category's names for the player, by language code ("pl", "pt_BR"); none shows the category
var category_lang:Dictionary[String, String] = {}
## What the provider's files say of the vehicle, for a list of vehicles to show; the core reads none
## of it. Who made it
var authors:PackedStringArray = []
## What it is, in a few words
var description:String = ""
## Notes written of it
var comments:String = ""


## The category's name in the player's language (category_name_of())
func category_name() -> String:
    return category_name_of(category, category_lang)


## The name of the category [param id] among its [param names] by language code: the one for the
## player's locale ("pt_BR"), else for its language ("pt"), else the English one; else the id itself
static func category_name_of(id:String, names:Dictionary[String, String]) -> String:
    var locale:String = TranslationServer.get_locale()
    for language:String in [locale, locale.get_slice("_", 0), CATEGORY_FALLBACK_LANGUAGE]:
        if names.has(language):
            return names[language]
    return id
