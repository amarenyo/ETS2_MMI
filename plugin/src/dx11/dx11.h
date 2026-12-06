#pragma once
#include <d3d11.h>
#include <dxgi.h>
#include "present.h"
#include "CreateTexture2D.h"

namespace dx11 {
    inline void init() {
        create_texture_2d::init();
        present::init();
    }

    inline void shutdown() {
        present::shutdown();
    }
}
