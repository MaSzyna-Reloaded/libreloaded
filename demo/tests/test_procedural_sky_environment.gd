extends ReloadedGutTest

## ProceduralSkyEnvironment - the core's basic sky - draws the world's environment and takes the
## player's Graphics settings into it as any SkyEnvironment does, and again as they change
## (libmaszyna#330: demo_3d's settings panel changed nothing).

## Frames for the sky to take a change in (SkyEnvironment._process())
const APPLY_FRAMES:int = 2
## A scenery's fog, other than EnvironmentNode's defaults [0..1, m]
const FOG_DENSITY:float = 0.4
const FOG_DISTANCE:float = 1200.0
## Adjustments other than the neutral 1
const ADJUSTED_BRIGHTNESS:float = 1.2
const ADJUSTED_CONTRAST:float = 0.9
const ADJUSTED_SATURATION:float = 1.3
## The night's own brightness and AgX contrast, and the day's AgX contrast
const NIGHT_BRIGHTNESS:float = 0.7
const DAY_AGX_CONTRAST:float = 1.2
const NIGHT_AGX_CONTRAST:float = 0.8
## A sun brighter than the light level gives
const SUN_ENERGY:float = 2.0
## SDFGI's light other than Godot's defaults
const SDFGI_ENERGY:float = 2.5
const SDFGI_BOUNCE_FEEDBACK:float = 0.9
## Auto exposure other than Godot's defaults, the night's its own
const AUTO_EXPOSURE_SPEED:float = 2.0
const DAY_AUTO_EXPOSURE_SCALE:float = 0.8
const DAY_AUTO_EXPOSURE_MIN_SENSITIVITY:float = 50.0
const DAY_AUTO_EXPOSURE_MAX_SENSITIVITY:float = 1600.0
const NIGHT_AUTO_EXPOSURE_SCALE:float = 0.1
const NIGHT_AUTO_EXPOSURE_MIN_SENSITIVITY:float = 200.0
const NIGHT_AUTO_EXPOSURE_MAX_SENSITIVITY:float = 3200.0
## A summer noon and midnight at the EnvironmentNode's place [h]
const NOON:float = 12.0
const MIDNIGHT:float = 0.0

var _environment_node:EnvironmentNode
var _sky:ProceduralSkyEnvironment
var _ssao_before:bool
var _motion_blur_before:bool
var _motion_blur_intensity_before:float
var _motion_blur_object_before:float
var _motion_blur_camera_movement_before:float
var _motion_blur_camera_rotation_before:float


func before_each() -> void:
    _ssao_before = bool(UserSettings.get_setting("render", "ssao_enabled", true))
    _motion_blur_before = bool(UserSettings.get_setting(
            "render", "motion_blur_enabled", SkyEnvironment.MOTION_BLUR_ENABLED_DEFAULT))
    _motion_blur_intensity_before = float(UserSettings.get_setting(
            "render", "motion_blur_intensity", SkyEnvironment.MOTION_BLUR_INTENSITY_DEFAULT))
    _motion_blur_object_before = float(UserSettings.get_setting("render",
            "motion_blur_object_multiplier", SkyEnvironment.MOTION_BLUR_OBJECT_MULTIPLIER_DEFAULT))
    _motion_blur_camera_movement_before = float(UserSettings.get_setting("render",
            "motion_blur_camera_movement_multiplier",
            SkyEnvironment.MOTION_BLUR_CAMERA_MOVEMENT_MULTIPLIER_DEFAULT))
    _motion_blur_camera_rotation_before = float(UserSettings.get_setting("render",
            "motion_blur_camera_rotation_multiplier",
            SkyEnvironment.MOTION_BLUR_CAMERA_ROTATION_MULTIPLIER_DEFAULT))
    _environment_node = EnvironmentNode.new()
    _environment_node.name = "EnvironmentNode"
    add_child(_environment_node)
    _sky = ProceduralSkyEnvironment.new()
    _sky.environment_node_path = NodePath("../EnvironmentNode")
    add_child(_sky)
    # as a scene wires them (demo_3d.tscn, the game's world.tscn)
    _environment_node.configuration_changed.connect(_sky.apply_configuration)
    await wait_idle_frames(APPLY_FRAMES)


func after_each() -> void:
    UserSettings.save_setting("render", "ssao_enabled", _ssao_before)
    UserSettings.save_setting("render", "motion_blur_enabled", _motion_blur_before)
    UserSettings.save_setting("render", "motion_blur_intensity", _motion_blur_intensity_before)
    UserSettings.save_setting(
            "render", "motion_blur_object_multiplier", _motion_blur_object_before)
    UserSettings.save_setting("render", "motion_blur_camera_movement_multiplier",
            _motion_blur_camera_movement_before)
    UserSettings.save_setting("render", "motion_blur_camera_rotation_multiplier",
            _motion_blur_camera_rotation_before)
    _sky.free()
    _environment_node.free()


func test_the_world_is_drawn_with_the_procedural_sky() -> void:
    var environment:Environment = get_viewport().find_world_3d().environment
    assert_not_null(environment, "the sky's environment is the world's")
    assert_true(environment.sky.sky_material is ProceduralSkyMaterial)


func test_the_player_s_graphics_settings_reach_the_environment() -> void:
    var environment:Environment = get_viewport().find_world_3d().environment
    var attributes:CameraAttributesPractical = get_viewport().find_world_3d().camera_attributes
    assert_eq(environment.ssao_enabled, _ssao_before, "as the settings have it")
    assert_eq(attributes.motion_blur_enabled, _motion_blur_before, "and so does motion blur")

    UserSettings.save_setting("render", "ssao_enabled", not _ssao_before)
    UserSettings.save_setting("render", "motion_blur_enabled", not _motion_blur_before)
    UserSettings.save_setting("render", "motion_blur_intensity", 0.6)
    UserSettings.save_setting("render", "motion_blur_object_multiplier", 0.8)
    UserSettings.save_setting("render", "motion_blur_camera_movement_multiplier", 0.005)
    UserSettings.save_setting("render", "motion_blur_camera_rotation_multiplier", 0.01)
    await wait_idle_frames(APPLY_FRAMES)

    assert_eq(environment.ssao_enabled, not _ssao_before, "and as they change")
    assert_eq(attributes.motion_blur_enabled, not _motion_blur_before, "motion blur follows")
    assert_almost_eq(attributes.motion_blur_intensity, 0.6, 0.0001, "its overall intensity")
    assert_almost_eq(attributes.motion_blur_velocity_multiplier_object,
            0.8, 0.0001, "object motion")
    assert_almost_eq(attributes.motion_blur_velocity_multiplier_camera_movement,
            0.005, 0.0001, "camera movement")
    assert_almost_eq(attributes.motion_blur_velocity_multiplier_camera_rotation,
            0.01, 0.0001, "camera rotation")
    assert_eq(attributes.motion_blur_activation_threshold, 0.0, "a low setting is not cut off")
    assert_gt(attributes.motion_blur_activation_smoothing, 0.0, "the engine divides by it")


func test_the_scenery_s_fog_reaches_the_environment() -> void:
    var environment:Environment = get_viewport().find_world_3d().environment

    _environment_node.fog_density = FOG_DENSITY
    _environment_node.fog_distance = FOG_DISTANCE
    await wait_idle_frames(APPLY_FRAMES)

    assert_almost_eq(environment.fog_density, FOG_DENSITY, 0.0001, "its density")
    assert_almost_eq(environment.fog_depth_end, FOG_DISTANCE, 0.001, "reached at its distance")
    assert_eq(environment.fog_depth_begin, 0.0, "growing from the camera")


## The light shines from where SimulationServer puts the sun, as bright as its light level
func test_the_sun_shines_from_where_the_server_puts_it() -> void:
    # the sky's WorldEnvironment is its internal child, the sun that one's child
    var sun:DirectionalLight3D = _sky.get_child(0, true).get_node_or_null(
            NodePath(ProceduralSkyEnvironment.SUN_NAME)) as DirectionalLight3D
    assert_not_null(sun, "the sky has its sun")
    if not sun:
        return
    assert_almost_eq(sun.global_basis.z.dot(SimulationServer.sun_get_direction()), 1.0, 0.001,
            "it shines along its -Z, from the sun")
    assert_almost_eq(sun.light_energy, SimulationServer.light_level, 0.001)
    _sky.sun_energy = SUN_ENERGY
    await wait_idle_frames(APPLY_FRAMES)
    assert_almost_eq(sun.light_energy, SimulationServer.light_level * SUN_ENERGY, 0.001, "times its sun_energy")


## The noon's ambient light is the day's, the midnight's the night's
func test_the_ambient_light_is_the_day_s_or_the_night_s() -> void:
    var environment:Environment = get_viewport().find_world_3d().environment
    var time_of_day:float = SimulationServer.time_of_day
    _environment_node.current_time = NOON
    await wait_idle_frames(APPLY_FRAMES)
    assert_true(SimulationServer.sun_get_direction().y > 0.5, "the noon sun is high")
    assert_almost_eq(environment.ambient_light_energy, _sky.day_ambient_energy, 0.001)
    assert_almost_eq(environment.ambient_light_sky_contribution, _sky.day_ambient_sky_contribution, 0.001)
    assert_true(environment.ambient_light_color.is_equal_approx(_sky.day_ambient_color))

    _environment_node.current_time = MIDNIGHT
    await wait_idle_frames(APPLY_FRAMES)

    assert_almost_eq(environment.ambient_light_energy, _sky.night_ambient_energy, 0.001)
    assert_true(environment.ambient_light_color.is_equal_approx(_sky.night_ambient_color))
    _environment_node.current_time = time_of_day


## The noon's fog light is the day's, the midnight's the night's - not the day's grey under the night
## sky (libmaszyna#330)
func test_the_fog_light_is_the_day_s_or_the_night_s() -> void:
    var environment:Environment = get_viewport().find_world_3d().environment
    var time_of_day:float = SimulationServer.time_of_day
    _environment_node.current_time = NOON
    await wait_idle_frames(APPLY_FRAMES)
    assert_true(environment.fog_light_color.is_equal_approx(_sky.day_fog_color))

    _environment_node.current_time = MIDNIGHT
    await wait_idle_frames(APPLY_FRAMES)

    assert_true(environment.fog_light_color.is_equal_approx(_sky.night_fog_color))
    _environment_node.current_time = time_of_day


## SDFGI's energy and bounces set on the sky reach the environment
func test_the_sdfgi_light_reaches_the_environment() -> void:
    var environment:Environment = get_viewport().find_world_3d().environment

    _sky.sdfgi_energy = SDFGI_ENERGY
    _sky.sdfgi_bounce_feedback = SDFGI_BOUNCE_FEEDBACK
    await wait_idle_frames(APPLY_FRAMES)

    assert_almost_eq(environment.sdfgi_energy, SDFGI_ENERGY, 0.001)
    assert_almost_eq(environment.sdfgi_bounce_feedback, SDFGI_BOUNCE_FEEDBACK, 0.001)


## The auto exposure set on the sky reaches the world's camera attributes, the day's at noon and the
## night's at midnight - a night all in fog is not kept as bright as a day in it
func test_the_auto_exposure_is_the_day_s_or_the_night_s() -> void:
    var time_of_day:float = SimulationServer.time_of_day
    _sky.auto_exposure_enabled = true
    _sky.auto_exposure_speed = AUTO_EXPOSURE_SPEED
    _sky.day_auto_exposure_scale = DAY_AUTO_EXPOSURE_SCALE
    _sky.day_auto_exposure_min_sensitivity = DAY_AUTO_EXPOSURE_MIN_SENSITIVITY
    _sky.day_auto_exposure_max_sensitivity = DAY_AUTO_EXPOSURE_MAX_SENSITIVITY
    _sky.night_auto_exposure_scale = NIGHT_AUTO_EXPOSURE_SCALE
    _sky.night_auto_exposure_min_sensitivity = NIGHT_AUTO_EXPOSURE_MIN_SENSITIVITY
    _sky.night_auto_exposure_max_sensitivity = NIGHT_AUTO_EXPOSURE_MAX_SENSITIVITY
    _environment_node.current_time = NOON
    await wait_idle_frames(APPLY_FRAMES)

    var attributes:CameraAttributesPractical = get_viewport().find_world_3d().camera_attributes
    assert_not_null(attributes, "the sky's camera attributes are the world's")
    if not attributes:
        _environment_node.current_time = time_of_day
        return
    assert_true(attributes.auto_exposure_enabled)
    assert_almost_eq(attributes.auto_exposure_speed, AUTO_EXPOSURE_SPEED, 0.001)
    assert_almost_eq(attributes.auto_exposure_scale, DAY_AUTO_EXPOSURE_SCALE, 0.001)
    assert_almost_eq(attributes.auto_exposure_min_sensitivity, DAY_AUTO_EXPOSURE_MIN_SENSITIVITY, 0.001)
    assert_almost_eq(attributes.auto_exposure_max_sensitivity, DAY_AUTO_EXPOSURE_MAX_SENSITIVITY, 0.001)

    _environment_node.current_time = MIDNIGHT
    await wait_idle_frames(APPLY_FRAMES)

    assert_almost_eq(attributes.auto_exposure_scale, NIGHT_AUTO_EXPOSURE_SCALE, 0.001)
    assert_almost_eq(attributes.auto_exposure_min_sensitivity, NIGHT_AUTO_EXPOSURE_MIN_SENSITIVITY, 0.001)
    assert_almost_eq(attributes.auto_exposure_max_sensitivity, NIGHT_AUTO_EXPOSURE_MAX_SENSITIVITY, 0.001)
    _environment_node.current_time = time_of_day


## The cloud cover washes the sky out to grey
func test_an_overcast_sky_is_grey() -> void:
    var material:ProceduralSkyMaterial = get_viewport().find_world_3d().environment.sky.sky_material
    _environment_node.cloudiness = 0.0
    _environment_node.precipitation = 0.0
    await wait_idle_frames(APPLY_FRAMES)
    var clear:float = material.sky_top_color.s

    _environment_node.cloudiness = 1.0
    await wait_idle_frames(APPLY_FRAMES)

    assert_lt(material.sky_top_color.s, clear, "less blue")
    assert_almost_eq(material.sky_top_color.s, 0.0, 0.001, "grey under a full cover")


## The midnight's sky is the night's fog colour, not black - the sky and what the fog hides are of
## one tone (libmaszyna#330)
func test_the_night_sky_is_the_night_s_fog_colour() -> void:
    var material:ProceduralSkyMaterial = get_viewport().find_world_3d().environment.sky.sky_material
    var time_of_day:float = SimulationServer.time_of_day
    _environment_node.current_time = MIDNIGHT
    await wait_idle_frames(APPLY_FRAMES)

    assert_true(material.sky_top_color.is_equal_approx(_sky.night_fog_color))
    assert_true(material.sky_horizon_color.is_equal_approx(_sky.night_fog_color))
    assert_almost_eq(material.energy_multiplier, 1.0, 0.001, "not as dark as the night's light level")
    _environment_node.current_time = time_of_day


## The picture's adjustments and AgX contrast are the day's at noon and the night's at midnight
func test_the_adjustments_are_the_day_s_or_the_night_s() -> void:
    var environment:Environment = get_viewport().find_world_3d().environment
    var time_of_day:float = SimulationServer.time_of_day
    _sky.day_adjustment_brightness = ADJUSTED_BRIGHTNESS
    _sky.day_adjustment_contrast = ADJUSTED_CONTRAST
    _sky.day_adjustment_saturation = ADJUSTED_SATURATION
    _sky.day_tonemap_agx_contrast = DAY_AGX_CONTRAST
    _sky.night_adjustment_brightness = NIGHT_BRIGHTNESS
    _sky.night_tonemap_agx_contrast = NIGHT_AGX_CONTRAST
    _environment_node.current_time = NOON
    await wait_idle_frames(APPLY_FRAMES)

    assert_true(environment.adjustment_enabled)
    assert_almost_eq(environment.adjustment_brightness, ADJUSTED_BRIGHTNESS, 0.001)
    assert_almost_eq(environment.adjustment_contrast, ADJUSTED_CONTRAST, 0.001)
    assert_almost_eq(environment.adjustment_saturation, ADJUSTED_SATURATION, 0.001)
    assert_almost_eq(environment.tonemap_agx_contrast, DAY_AGX_CONTRAST, 0.001)

    _environment_node.current_time = MIDNIGHT
    await wait_idle_frames(APPLY_FRAMES)

    assert_almost_eq(environment.adjustment_brightness, NIGHT_BRIGHTNESS, 0.001)
    assert_almost_eq(environment.tonemap_agx_contrast, NIGHT_AGX_CONTRAST, 0.001)
    _environment_node.current_time = time_of_day


## The shadow settings have their default values in the running game too (ReloadedProjectSettings,
## registered by the ReloadedPlugins autoload), not only in the editor
func test_the_shadow_settings_have_their_defaults_as_the_game_runs() -> void:
    assert_eq(ProjectSettings.property_get_revert(SkyEnvironment.SHADOW_TEXTURE_QUALITY_SETTING),
            SkyEnvironment.SHADOW_TEXTURE_QUALITY, "the shadow texture quality")
    assert_eq(ProjectSettings.property_get_revert(SkyEnvironment.POSITIONAL_SHADOW_TEXTURE_QUALITY_SETTING),
            SkyEnvironment.POSITIONAL_SHADOW_TEXTURE_QUALITY, "the positional shadow texture quality")
    assert_eq(ProjectSettings.property_get_revert(SkyEnvironment.SHADOW_SCENERY_MAX_DISTANCE_SETTING),
            SkyEnvironment.SHADOW_SCENERY_MAX_DISTANCE, "the sun's shadow distance")
    assert_eq(ProjectSettings.property_get_revert(SkyEnvironment.SHADOW_CABIN_MAX_DISTANCE_SETTING),
            SkyEnvironment.SHADOW_CABIN_MAX_DISTANCE, "the sun's shadow distance in a cab")
    assert_eq(ProjectSettings.property_get_revert(SkyEnvironment.SHADOW_CABIN_SPLIT_SETTINGS[0]),
            SkyEnvironment.SHADOW_CABIN_SPLITS[0], "the sun's first split in a cab")


## In a cab the sun's shadow takes the cab's reach, splits, blur and biases, and the scenery's again
## once the camera leaves it
func test_the_sun_s_shadow_takes_the_cab_s_settings_in_a_cab() -> void:
    var sun:DirectionalLight3D = _sky.get_child(0, true).get_node_or_null(
            NodePath(ProceduralSkyEnvironment.SUN_NAME)) as DirectionalLight3D
    var vehicle:RID = VehicleServer.vehicle_create()
    var controller:RID = VehicleServer.controller_create()
    VehicleServer.controller_configure(controller, RoadVehicleController.new())
    VehicleServer.vehicle_bind_controller(vehicle, controller)
    var cabin:RID = VehicleServer.cabin_create()
    VehicleServer.vehicle_cabin_attach(vehicle, cabin)

    PlayerServer.player_enter_vehicle(vehicle)
    await wait_idle_frames(APPLY_FRAMES)
    assert_eq(PlayerCameraServer.camera_get_mode(), PlayerCameraServer.CAMERA_MODE_CABIN, "the camera is in the cab")
    assert_almost_eq(sun.directional_shadow_max_distance,
            float(ProjectSettings.get_setting(SkyEnvironment.SHADOW_CABIN_MAX_DISTANCE_SETTING)), 0.001, "the cab's reach")
    assert_almost_eq(sun.directional_shadow_split_1,
            float(ProjectSettings.get_setting(SkyEnvironment.SHADOW_CABIN_SPLIT_SETTINGS[0])), 0.00001, "the cab's split")
    assert_almost_eq(sun.shadow_normal_bias,
            float(ProjectSettings.get_setting(SkyEnvironment.SHADOW_CABIN_NORMAL_BIAS_SETTING)), 0.001, "the cab's bias")

    PlayerCameraServer.camera_set_mode(PlayerCameraServer.CAMERA_MODE_FREE)
    await wait_idle_frames(APPLY_FRAMES)
    assert_almost_eq(sun.directional_shadow_max_distance,
            float(ProjectSettings.get_setting(SkyEnvironment.SHADOW_SCENERY_MAX_DISTANCE_SETTING)), 0.001, "the scenery's reach")
    assert_almost_eq(sun.directional_shadow_split_1,
            float(ProjectSettings.get_setting(SkyEnvironment.SHADOW_SCENERY_SPLIT_SETTINGS[0])), 0.00001, "the scenery's split")

    PlayerServer.player_leave_vehicle()
    VehicleServer.vehicle_free(vehicle)
    VehicleServer.controller_free(controller)
    VehicleServer.cabin_free(cabin)


## The omni and spot lights' shadows (a street lamp's) have a texture quality of their own: their
## atlas is its map whatever the sun's is, and the light nearest the camera has a quadrant of its own
func test_the_positional_shadow_atlas_follows_its_own_texture_quality() -> void:
    var quality_before:Variant = ProjectSettings.get_setting(SkyEnvironment.POSITIONAL_SHADOW_TEXTURE_QUALITY_SETTING)
    var sun_quality_before:Variant = ProjectSettings.get_setting(SkyEnvironment.SHADOW_TEXTURE_QUALITY_SETTING)
    ProjectSettings.set_setting(SkyEnvironment.SHADOW_TEXTURE_QUALITY_SETTING, SkyEnvironment.ShadowTextureQuality.MAXIMUM)
    var viewport:Viewport = _sky.get_viewport()

    for quality:int in [SkyEnvironment.ShadowTextureQuality.LOW, SkyEnvironment.ShadowTextureQuality.HIGH]:
        ProjectSettings.set_setting(SkyEnvironment.POSITIONAL_SHADOW_TEXTURE_QUALITY_SETTING, quality)
        await wait_idle_frames(APPLY_FRAMES)
        assert_eq(viewport.positional_shadow_atlas_size, SkyEnvironment.SHADOW_TEXTURE_QUALITY_SIZES[quality])
    assert_eq(viewport.get_positional_shadow_atlas_quadrant_subdiv(0), Viewport.SHADOW_ATLAS_QUADRANT_SUBDIV_1,
            "the nearest light has a quadrant of its own")

    ProjectSettings.set_setting(SkyEnvironment.POSITIONAL_SHADOW_TEXTURE_QUALITY_SETTING, quality_before)
    ProjectSettings.set_setting(SkyEnvironment.SHADOW_TEXTURE_QUALITY_SETTING, sun_quality_before)


## The shadow atlas is the sun's map of the shadow texture quality
func test_the_shadow_atlas_is_the_texture_quality_s_map() -> void:
    var quality_before:Variant = ProjectSettings.get_setting(SkyEnvironment.SHADOW_TEXTURE_QUALITY_SETTING)
    ProjectSettings.set_setting(SkyEnvironment.SHADOW_TEXTURE_QUALITY_SETTING, SkyEnvironment.ShadowTextureQuality.MEDIUM)
    var resolution:int = SkyEnvironment.SHADOW_TEXTURE_QUALITY_SIZES[SkyEnvironment.ShadowTextureQuality.MEDIUM]
    await wait_idle_frames(APPLY_FRAMES)
    assert_eq(_sky.get_shadow_atlas_size(), resolution, "the sun's map")

    ProjectSettings.set_setting(SkyEnvironment.SHADOW_TEXTURE_QUALITY_SETTING, SkyEnvironment.ShadowTextureQuality.MAXIMUM)
    await wait_idle_frames(APPLY_FRAMES)
    assert_eq(_sky.get_shadow_atlas_size(),
            SkyEnvironment.SHADOW_TEXTURE_QUALITY_SIZES[SkyEnvironment.ShadowTextureQuality.MAXIMUM], "the maximum's map")

    ProjectSettings.set_setting(SkyEnvironment.SHADOW_TEXTURE_QUALITY_SETTING, quality_before)
