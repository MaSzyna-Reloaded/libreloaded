extends GutHookScript

const TEST_SETTINGS_PATH:String = "user://test_settings.cfg"

## The tests drive the simulation themselves: no SimulationRuntime is placed, so no frame moves
## SimulationServer's clock - a test steps it tick by tick (MaszynaGutTest.step(),
## wait_simulated_until()), and its result does not depend on how fast the machine renders frames.
## The simulation is unpaused and at speed 1 for every test.


func run() -> void:
    # the tests' own settings: what a test sets (the game's directory of its fixtures) never reaches
    # the player's settings.cfg
    UserSettings.config_path = TEST_SETTINGS_PATH
    # loaded at registration, on the main thread: the headless dummy renderer takes no resource made
    # on a worker (ResourceLazyLoader); a test of lazy loading turns it on itself, with loaders of its
    # own that make none
    ResourceLazyLoader.lazy_loading = false
    SimulationServer.simulation_unpause()
    SimulationServer.simulation_reset_speed()
