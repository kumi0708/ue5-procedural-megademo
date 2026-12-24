#include "HAL/IConsoleManager.h"
#include "Modules/ModuleManager.h"

// URendererSettings expects these two Niagara variables. This project disables Niagara, and the resulting log errors
// would make every cook and commandlet report failure. The module loads before engine settings so the names exist.
static TAutoConsoleVariable<int32> CVarX(TEXT("fx.GPUSimulationTextureSizeX"), 1024, TEXT("Unused: Niagara is disabled in this project."));
static TAutoConsoleVariable<int32> CVarY(TEXT("fx.GPUSimulationTextureSizeY"), 1024, TEXT("Unused: Niagara is disabled in this project."));

IMPLEMENT_MODULE(FDefaultModuleImpl, ProceduralMegademoEarly);
