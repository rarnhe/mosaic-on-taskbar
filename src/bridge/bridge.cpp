#ifdef TASKBAR_DIAGNOS
#include "../diagnostics/async_log.h"
#endif
#include <sstream>
#include <iomanip>
#include <thread>
#include "../watcher/measurement.h"
#include "../composition/desktop.h"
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
#undef GetCurrentTime
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.Foundation.Collections.h>
using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
namespace {
#ifdef TASKBAR_DIAGNOS
#include "../diagnostics/logging.inc"
#else
#define Log(...) ((void)0)
#define LogHr(...) ((void)0)
#define LogException(...) ((void)0)
#define DumpTaskbar(...) ((void)0)
#endif
#include "../taskbar/native_probe.inc"
#include "../watcher/taskbar_watch.inc"
#include "../watcher/observer.inc"
#include "tap.inc"
