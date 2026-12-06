#pragma once
#include <vector>
#include <cstdint>
#include "mmi_manager.h"

class MmiRenderer
{
public:
    static MmiRenderer& Instance();

    void Init(uint32_t width = 1920, uint32_t height = 1080);
    void Resize(uint32_t width, uint32_t height);

    // Renders the full Material 3 Expressive MMI frame into outRgbaBuffer (size = width * height * 4)
    // sourceGpsRgba: live captured original ETS2 GPSWindow texture (if available)
    void RenderFrame(std::vector<uint8_t>& outRgbaBuffer,
                     const uint8_t* sourceGpsRgba = nullptr,
                     uint32_t sourceGpsWidth = 0,
                     uint32_t sourceGpsHeight = 0);

private:
    MmiRenderer();
    ~MmiRenderer();

    void EnsureD2DResources();
    void ReleaseD2DResources();

    uint32_t m_width = 1920;
    uint32_t m_height = 1080;
    float m_animTime = 0.0f;
    float m_currentHue = 155.0f; // Smoothly interpolated Material You seed hue
};
