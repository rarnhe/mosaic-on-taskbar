#include "../../diagnostics/async_log.h"
#include "../watcher/weather_state.h"
#include "../shared/display.h"
#include "../shared/native_peer.h"
#include "../watcher/discovery.h"
#include "../watcher/gap_overlay.h"
#include "../../unload/cleanup_runtime.h"
// XAML DLL entry points are exported by CMake for both compilers.
#include <algorithm>

#include <memory>
#include <chrono>
#include <vector>
#include <cstring>
#include <ocidl.h>
#include <xamlom.h>
#undef GetCurrentTime
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.Foundation.Collections.h>
using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
namespace {
#include "../../diagnostics/xaml_logging.inc"
#include "weather_watch.inc"
#include "observer.inc"
#include "tap.inc"
