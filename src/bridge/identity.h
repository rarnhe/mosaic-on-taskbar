#pragma once
#include <windows.h>
#include <unknwn.h>
#include <string_view>
inline constexpr CLSID DiagnosticTapId={0x41e438b1,0x7914,0x4c6c,{0x92,0x4a,0x3f,0xb9,0x73,0x11,0x5e,0x82}};
inline constexpr CLSID ReleaseTapId={0x8923de21,0xf976,0x4a2e,{0xa4,0x05,0x19,0x36,0xe3,0xaa,0xcb,0x90}};
#ifdef TASKBAR_DIAGNOS
inline constexpr auto TapId=DiagnosticTapId;
inline constexpr wchar_t LibraryName[]=L"MosaicTaskbarDiagnos.dll";
#else
inline constexpr auto TapId=ReleaseTapId;
inline constexpr wchar_t LibraryName[]=L"MosaicTaskbar.dll";
#endif
inline constexpr bool WidgetButton(std::wstring_view name){return name==L"Taskbar.AugmentedEntryPointButton";}
