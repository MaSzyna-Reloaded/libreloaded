extends ReloadedGutTest

## The date and time the player chose for a load (SceneryContentNode.start_datetime_override) stand
## in for the clock and the day of the year the scenery declares, and the weather chosen
## (weather_override) for its cloud cover and precipitation; without them the scenery's own stand

const START:Dictionary = {"year": 2025, "month": 12, "day": 24, "hour": 6, "minute": 15}
## START's hour and minute as the environment's clock
const START_TIME_OF_DAY:float = 6.25
const DECLARED_START_TIME:float = 17.5
## How far off the clock may be [h]
const TOLERANCE:float = 0.0001
## The 32nd day of a year is the 1st of February
const DAY_OF_YEAR:int = 32
const DAY_OF_YEAR_YEAR:int = 2025
const DAY_OF_YEAR_DATE:Dictionary = {"year": 2025, "month": 2, "day": 1}
## A cloud cover none of the presets has (EnvironmentNode.WEATHER_PRESETS)
const OTHER_CLOUD_COVER:float = 0.42

var _environment:EnvironmentNode
var _world:World
## The simulation's clock and date before the test, given back after it
var _previous_time:float = 0.0
var _previous_date:Vector3i = Vector3i.ZERO
var _previous_weather:SimulationServer.Weather = SimulationServer.WEATHER_CLEAR
var _previous_cloud_cover:float = 0.0


func before_each() -> void:
    _previous_time = SimulationServer.time_of_day
    _previous_weather = SimulationServer.weather
    _previous_cloud_cover = SimulationServer.cloud_cover
    _previous_date = Vector3i(
        SimulationServer.date_get_year(), SimulationServer.date_get_month(), SimulationServer.date_get_day())
    _environment = EnvironmentNode.new()
    add_child(_environment)
    _world = World.new()
    _world.autoload = false
    _world.scenery = CompiledScenery.new()
    _world.declared_start_time = DECLARED_START_TIME
    add_child(_world)
    _world.environment_node_path = _world.get_path_to(_environment)


func after_each() -> void:
    await _world.clear()
    _world.queue_free()
    _environment.queue_free()
    await wait_idle_frames(1)
    SimulationServer.date_set(_previous_date.x, _previous_date.y, _previous_date.z)
    SimulationServer.time_of_day = _previous_time
    SimulationServer.weather = _previous_weather
    SimulationServer.cloud_cover = _previous_cloud_cover


func test_the_chosen_date_and_time_replace_the_declared_ones() -> void:
    _world.start_datetime_override = START

    await _world.load()

    assert_almost_eq(SimulationServer.time_of_day, START_TIME_OF_DAY, TOLERANCE)
    assert_eq(SimulationServer.date_get_year(), START["year"])
    assert_eq(SimulationServer.date_get_month(), START["month"])
    assert_eq(SimulationServer.date_get_day(), START["day"])


func test_without_a_choice_the_scenery_starts_at_its_declared_clock() -> void:
    await _world.load()

    assert_almost_eq(SimulationServer.time_of_day, DECLARED_START_TIME, TOLERANCE)


func test_the_chosen_weather_brings_its_preset() -> void:
    _world.weather_overridden = true
    _world.weather_override = SimulationServer.WEATHER_CLOUDY

    await _world.load()
    await wait_idle_frames(1)

    assert_eq(SimulationServer.weather, SimulationServer.WEATHER_CLOUDY)
    assert_almost_eq(SimulationServer.cloud_cover,
            EnvironmentNode.WEATHER_PRESETS[SimulationServer.WEATHER_CLOUDY]["cloudiness"], TOLERANCE)


func test_the_chosen_weather_brings_its_preset_when_it_is_the_weather_already() -> void:
    _environment.cloudiness = OTHER_CLOUD_COVER
    _world.weather_overridden = true
    _world.weather_override = _environment.weather

    await _world.load()
    await wait_idle_frames(1)

    assert_almost_eq(SimulationServer.cloud_cover,
            EnvironmentNode.WEATHER_PRESETS[_environment.weather]["cloudiness"], TOLERANCE)


func test_a_day_of_the_year_is_its_date() -> void:
    var date:Dictionary = SceneryContentNode.date_from_day_of_year(DAY_OF_YEAR, DAY_OF_YEAR_YEAR)

    for key:String in DAY_OF_YEAR_DATE:
        assert_eq(date[key], DAY_OF_YEAR_DATE[key], key)
