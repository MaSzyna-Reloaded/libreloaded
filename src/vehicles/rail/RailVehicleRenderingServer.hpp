#pragma once
#include "vehicles/base/VehicleRenderingServer.hpp"

namespace godot {
    /* What a rail vehicle looks like, drawn (VehicleRenderingServer): where RailVehicleServer places
     * it on its track, its bogies turned towards their own track and its wheels by the distance
     * rolled (RailVehicleAppearance). A plugin's renderer derives from it and stands in its place
     * under the same singleton. */
    class RailVehicleRenderingServer : public VehicleRenderingServer {
            GDCLASS(RailVehicleRenderingServer, VehicleRenderingServer)

        private:
            static RailVehicleRenderingServer *singleton;
            /* The most axles of a vehicle its channels name, and their names by the axle's place
             * from the front ("axle.<n>.angle", the model format's) */
            static constexpr int MAX_AXLE_CHANNELS = 32;
            Vector<StringName> axle_channels;
            /* The headlights' channels of the model format, by end and side, as
             * _fill_channels() reads them: the front's left, right and upper, the rear's */
            Vector<StringName> headlight_channels;
            /* The red markers' channels of the model format, by end and side, as _fill_channels()
             * reads them: the front's left and right, the rear's */
            Vector<StringName> redmarker_channels;
            /* The model format's channels of the passengers' compartments' lights and of the cab
             * light of each end's cab */
            StringName interior_channel = "interior.level";
            StringName cab_front_channel = "cab.front.level";
            StringName cab_rear_channel = "cab.rear.level";

            void _on_cabin_light_level_changed(const RID &p_cabin, double p_level);

        protected:
            static void _bind_methods() {}

            bool _vehicle_get_placement(const RID &p_vehicle, Transform3D &p_r_transform) const override;
            void _bind_running_gear(const RID &p_vehicle, Visual &p_visual) override;
            void _pose_running_gear(const RID &p_vehicle, Visual &p_visual) override;
            void _fill_channels(const RID &p_vehicle, Visual &p_visual) override;

        public:
            static RailVehicleRenderingServer *get_instance();

            RailVehicleRenderingServer();
            ~RailVehicleRenderingServer() override;
    };
} // namespace godot
