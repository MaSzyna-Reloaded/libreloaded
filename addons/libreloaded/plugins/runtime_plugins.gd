@tool
extends Node

## The plugins a game takes at run time (RuntimePluginServer), as the ones the player turned on:
## loaded as the game starts, the entries of the ones that ask for the scene tree (`add_to_scene_tree` of their
## plugin.json) added here, under the scene tree's root, before the main scene. An autoload of the game's after every autoload that registers a component of the game's own
## (RuntimePluginServer.component_register()), since what a plugin requires is checked against them.


func _init() -> void:
    for plugin:RuntimePlugin in RuntimePluginServer.plugins_load():
        add_child(plugin)
