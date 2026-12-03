#pragma once

#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace godot {
    /* What a vehicle's destination displays show (the vehicle profile's head and side displays): the
     * train of its trainset's run - its number, name, the stations it runs from and to and stops at
     * next - and the wagon's number in the trainset, of the context a vehicle's models are handed (the
     * vehicle's RID). The data the displays read is the trainset's (RailVehicleServer) and the run's
     * (StationServer); DynamicTextureServer draws them. */
    class VehicleDisplays {
        public:
            static constexpr const char *HEAD_DISPLAY = "vehicle.head_display";
            static constexpr const char *SIDE_DISPLAY = "vehicle.side_display";
            /// The inputs of the head display; the side display's add WAGON
            static PackedStringArray head_inputs();
            static PackedStringArray side_inputs();
            static constexpr const char *NUMBER = "number";
            static constexpr const char *NAME = "name";
            static constexpr const char *FROM = "from";
            static constexpr const char *TO = "to";
            static constexpr const char *VIA = "via";
            static constexpr const char *WAGON = "wagon";
            /// The next stops a display names at most
            static constexpr int VIA_STOPS = 3;

            /// The head display's inputs of the vehicle `p_context`; none of no run
            static Dictionary head_resolve(const Variant &p_context);
            /// The side display's: the head's and the wagon's number
            static Dictionary side_resolve(const Variant &p_context);
            /* A platform's display: the next departures from its station - the context a placed model
             * is handed: {station, platform, track} - the first's time, number, destination, the stops
             * on the way and its delay, the next ones after it in a line each */
            static constexpr const char *PLATFORM_DISPLAY = "station.platform_display";
            static constexpr const char *STATION = "station";
            static constexpr const char *PLATFORM = "platform";
            static constexpr const char *TRACK = "track";
            static constexpr const char *TIME = "time";
            static constexpr const char *DELAY = "delay";
            static constexpr const char *NEXT = "next";
            /// The departures after the first a platform's display names
            static constexpr int NEXT_DEPARTURES = 2;
            static PackedStringArray platform_inputs();
            static Dictionary platform_resolve(const Variant &p_context);
            /* A station's name board: its station's name, of its context ({station}) */
            static constexpr const char *NAME_BOARD = "station.name_board";
            static Dictionary name_board_resolve(const Variant &p_context);
            /* The core's style of a name board: white on navy in a sans of its own, as long as the
             * name (DrawingServer::drawing_set_needed_width()) */
            static constexpr const char *NAME_BOARD_STYLE = "name_board";
            static constexpr const char *NAME_BOARD_SCRIPT = "res://addons/libreloaded/displays/name_board.lua";
            /// The types registered with DynamicTextureServer, shown anew as a run moves on
            static void displays_register();
            /// A run made, freed or moved on: the vehicles' displays shown anew
            static void runs_changed();
    };
} // namespace godot
