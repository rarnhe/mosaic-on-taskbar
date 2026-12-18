#include "../../diagnostics/async_log.h"
#include "../taskbar/layer.h"
#include "runtime.h"
// XAML DLL entry points are exported by CMake for both compilers.
#include <algorithm>

#include <memory>
#include <chrono>
#include <vector>
#include <cstring>
#include <ocidl.h>
#include <xamlom.h>
#include <uiautomationclient.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Input.h>
#include <winrt/Windows.Devices.Input.h>
#undef GetCurrentTime
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.Foundation.Collections.h>
using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
namespace {
#include "../../diagnostics/logging.inc"
#include "native_probe.inc"
#include "taskbar_watch.inc"
#include "observer.inc"
#include "tap.inc"
