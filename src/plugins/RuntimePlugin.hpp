#pragma once
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/core/gdvirtual.gen.inc>

namespace godot {
    /* The entry of a plugin a game takes at run time (RuntimePluginServer): a script of the plugin
     * extending this class, loaded by the path its plugin.json names and added under the scene
     * tree's root. It is told when its plugin is enabled - as it enters the tree, before the main
     * scene - and when it is disabled - as it leaves it. A plugin made of a GDExtension alone
     * needs none: its library runs from its own initialisation, and may register a subclass. */
    class RuntimePlugin : public Node {
            GDCLASS(RuntimePlugin, Node)

        protected:
            static void _bind_methods();
            // NOLINTNEXTLINE(bugprone-derived-method-shadowing-base-method): Godot's GDCLASS dispatches to this name
            void _notification(int p_what);

            GDVIRTUAL0(_plugin_enable)
            GDVIRTUAL0(_plugin_disable)
    };
} // namespace godot
