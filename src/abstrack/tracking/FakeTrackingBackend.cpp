// Stand-in backend so the GUI can be developed before the each OS is finished
#include "abstrack/tracking/Tracking.hpp"

namespace {

class FakeTrackingBackend : public TrackingBackend {
public:
    TrackpadInfo GetTrackpadInfo() override {
        // ~typical laptop trackpad
        return {true, 110.0f, 70.0f};
    }

    void ApplySettings(const TrackingSettings& settings) override {
        lastSettings = settings;
    }

    bool GetFingerPosition(float&, float&) override { return false; }

private:
    TrackingSettings lastSettings;
};

} // namespace

std::unique_ptr<TrackingBackend> CreateTrackingBackend() {
    return std::make_unique<FakeTrackingBackend>();
}
