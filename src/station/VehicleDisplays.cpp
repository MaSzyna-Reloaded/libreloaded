#include "station/VehicleDisplays.hpp"

#include "rendering/DynamicTextureServer.hpp"
#include "simulation/SimulationServer.hpp"
#include "station/StationServer.hpp"
#include "utils/Units.hpp"
#include "vehicles/rail/RailVehicleServer.hpp"
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

namespace godot {
    PackedStringArray VehicleDisplays::head_inputs() {
        return {NUMBER, NAME, FROM, TO, VIA};
    }

    PackedStringArray VehicleDisplays::side_inputs() {
        PackedStringArray inputs = head_inputs();
        inputs.push_back(WAGON);
        return inputs;
    }

    Dictionary VehicleDisplays::head_resolve(const Variant &p_context) {
        Dictionary inputs;
        const RailVehicleServer *vehicles = RailVehicleServer::get_instance();
        const StationServer *stations = StationServer::get_instance();
        if (p_context.get_type() != Variant::RID || vehicles == nullptr || stations == nullptr) {
            return inputs;
        }
        const RID trainset = vehicles->vehicle_get_trainset(p_context);
        const RID run = trainset.is_valid() ? stations->run_find_by_trainset(trainset) : RID();
        const RID timetable = run.is_valid() ? stations->run_get_timetable(run) : RID();
        if (!timetable.is_valid()) {
            return inputs;
        }
        const String category = stations->timetable_get_train_category(timetable);
        const String label = stations->timetable_get_train_label(timetable);
        inputs[NUMBER] = (category + String(" ") + label).strip_edges();
        inputs[NAME] = stations->timetable_get_train_name(timetable);
        const RID origin = stations->timetable_get_origin(timetable);
        const RID destination = stations->timetable_get_destination(timetable);
        inputs[FROM] = origin.is_valid() ? stations->station_get_name(origin) : String();
        inputs[TO] = destination.is_valid() ? stations->station_get_name(destination) : String();
        // the next stops after where the run stands, its destination left out
        PackedStringArray via;
        for (int entry = MAX(stations->run_get_current_entry(run) + 1, 1);
             entry < stations->timetable_get_entry_count(timetable) && via.size() < VIA_STOPS; ++entry) {
            const RID station = stations->timetable_entry_get_station(timetable, entry);
            if (stations->timetable_entry_is_stop(timetable, entry) && station.is_valid() && station != destination) {
                via.push_back(stations->station_get_name(station));
            }
        }
        inputs[VIA] = String(", ").join(via);
        return inputs;
    }

    Dictionary VehicleDisplays::side_resolve(const Variant &p_context) {
        Dictionary inputs = head_resolve(p_context);
        const RailVehicleServer *vehicles = RailVehicleServer::get_instance();
        if (p_context.get_type() != Variant::RID || vehicles == nullptr) {
            return inputs;
        }
        const RID trainset = vehicles->vehicle_get_trainset(p_context);
        const int64_t place = trainset.is_valid() ? vehicles->trainset_get_vehicles(trainset).find(p_context) : -1;
        inputs[WAGON] = place >= 0 ? String::num_int64(place + 1) : String();
        return inputs;
    }

    PackedStringArray VehicleDisplays::platform_inputs() {
        return {STATION, PLATFORM, TRACK, TIME, NUMBER, TO, VIA, DELAY, NEXT};
    }

    /* A time of day [h] as "HH:MM" */
    static String clock_text(const double p_hours) {
        const auto hours_of_day = static_cast<double>(Units::HOURS_PER_DAY);
        const int64_t minutes = static_cast<int64_t>(
                Math::round(Math::fposmod(p_hours, hours_of_day) * static_cast<double>(Units::MINUTES_PER_HOUR)));
        return vformat(
                "%02d:%02d", (minutes / Units::MINUTES_PER_HOUR) % Units::HOURS_PER_DAY,
                minutes % Units::MINUTES_PER_HOUR);
    }

    Dictionary VehicleDisplays::platform_resolve(const Variant &p_context) {
        Dictionary inputs;
        const StationServer *stations = StationServer::get_instance();
        const SimulationServer *simulation = SimulationServer::get_instance();
        if (p_context.get_type() != Variant::DICTIONARY || stations == nullptr || simulation == nullptr) {
            return inputs;
        }
        const Dictionary context = p_context;
        inputs[STATION] = context.get(STATION, String());
        inputs[PLATFORM] = context.get(PLATFORM, String());
        inputs[TRACK] = context.get(TRACK, String());
        const RID station = stations->station_find_by_name(String(context.get(STATION, String())));
        if (!station.is_valid()) {
            return inputs;
        }
        // the departures from the station not yet made, by their planned times
        const double now = simulation->get_time_of_day();
        Array departures;
        for (const Variant &item: stations->run_list()) {
            const RID run = item;
            const RID timetable = stations->run_get_timetable(run);
            for (int entry = MAX(stations->run_get_current_entry(run), 0);
                 entry < stations->timetable_get_entry_count(timetable); ++entry) {
                if (stations->timetable_entry_get_station(timetable, entry) == station &&
                    stations->timetable_entry_is_stop(timetable, entry)) {
                    const double at =
                            stations->timetable_entry_get_departure(timetable, entry) + stations->run_get_offset(run);
                    departures.push_back(Array::make(at, run, entry));
                    break;
                }
            }
        }
        departures.sort();
        PackedStringArray next;
        for (int index = 0; index < departures.size(); ++index) {
            const Array departure = departures[index];
            const RID run = departure[1];
            const RID timetable = stations->run_get_timetable(run);
            const RID destination = stations->timetable_get_destination(timetable);
            const String number = (stations->timetable_get_train_category(timetable) + String(" ") +
                                   stations->timetable_get_train_label(timetable))
                                          .strip_edges();
            const String to = destination.is_valid() ? stations->station_get_name(destination) : String();
            if (index == 0) {
                inputs[TIME] = clock_text(departure[0]);
                inputs[NUMBER] = number;
                inputs[TO] = to;
                PackedStringArray via;
                for (int entry = int(departure[2]) + 1;
                     entry < stations->timetable_get_entry_count(timetable) && via.size() < VIA_STOPS; ++entry) {
                    const RID stop = stations->timetable_entry_get_station(timetable, entry);
                    if (stations->timetable_entry_is_stop(timetable, entry) && stop.is_valid() && stop != destination) {
                        via.push_back(stations->station_get_name(stop));
                    }
                }
                inputs[VIA] = String(", ").join(via);
                const double delay = stations->run_get_delay(run, now);
                inputs[DELAY] = delay >= 1.0 ? vformat("+%d min", static_cast<int64_t>(delay)) : String();
                continue;
            }
            if (next.size() >= NEXT_DEPARTURES) {
                break;
            }
            next.push_back(vformat("%s %s %s", clock_text(departure[0]), number, to));
        }
        inputs[NEXT] = String("\n").join(next);
        return inputs;
    }

    Dictionary VehicleDisplays::name_board_resolve(const Variant &p_context) {
        Dictionary inputs;
        if (p_context.get_type() == Variant::DICTIONARY) {
            inputs[STATION] = Dictionary(p_context).get(STATION, String());
        }
        return inputs;
    }

    void VehicleDisplays::runs_changed() {
        DynamicTextureServer *textures = DynamicTextureServer::get_instance();
        ERR_FAIL_NULL(textures);
        textures->type_refresh(HEAD_DISPLAY);
        textures->type_refresh(SIDE_DISPLAY);
        textures->type_refresh(PLATFORM_DISPLAY);
    }

    void VehicleDisplays::displays_register() {
        DynamicTextureServer *textures = DynamicTextureServer::get_instance();
        StationServer *stations = StationServer::get_instance();
        ERR_FAIL_NULL(textures);
        ERR_FAIL_NULL(stations);
        textures->type_register(HEAD_DISPLAY, head_inputs(), callable_mp_static(&VehicleDisplays::head_resolve));
        textures->type_register(SIDE_DISPLAY, side_inputs(), callable_mp_static(&VehicleDisplays::side_resolve));
        textures->type_register(
                PLATFORM_DISPLAY, platform_inputs(), callable_mp_static(&VehicleDisplays::platform_resolve));
        textures->type_register(
                NAME_BOARD, PackedStringArray{STATION}, callable_mp_static(&VehicleDisplays::name_board_resolve));
        textures->style_register(NAME_BOARD_STYLE, NAME_BOARD_SCRIPT, PackedStringArray{NAME_BOARD});
        // a run made, freed or moved on to its next entry shows its trains' displays anew
        const Callable refresh = callable_mp_static(&VehicleDisplays::runs_changed);
        stations->connect(StationServer::run_entry_changed_signal, refresh.unbind(2));
        stations->connect(StationServer::run_created_signal, refresh.unbind(1));
        stations->connect(StationServer::run_freed_signal, refresh.unbind(1));
    }
} // namespace godot
