#pragma once
#include <d3d11.h>
#include <vector>

namespace mmi::screen_fit {

constexpr double kCanvasWidth = 1920.0;
constexpr double kCanvasHeight = 1080.0;
constexpr uint32_t kScreenWidth = 1920;
constexpr uint32_t kScreenHeight = 1080;

struct ScreenFit {
    bool valid = false;
    // Direct2D affine transform matrix: x' = a*x + c*y + e, y' = b*x + d*y + f
    // array indices: 0=a, 1=b, 2=c, 3=d, 4=e, 5=f
    double canvasToTexel[6] = {};
    double texelToCanvas[6] = {};
    bool fromGeometry = false;
    double canvasW = 1920.0, canvasH = 1080.0;
    double designOffsetY = 0.0;
    double measuredAspect = 1.777778;
};

// mode: 0 = off, 1 = measure & apply (default), 2 = measure and log only
void FitInit(int mode = 1);
bool FitEnabled();
void FitReset(const char* reason);

void FitOnCreateInputLayout(ID3D11InputLayout* layout, const D3D11_INPUT_ELEMENT_DESC* elements, UINT count);

bool FitNeedsGeometry();
void FitCaptureGeometry(ID3D11DeviceContext* ctx, UINT indexCount, UINT startIndex, INT baseVertex);

ScreenFit FitGet();

} // namespace mmi::screen_fit
