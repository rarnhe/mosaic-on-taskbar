# Geometry is the sole native D2D boundary. No device/bitmap/render target
# API or graphics interop is allowed anywhere in production sources.
file(GLOB_RECURSE sources "${ROOT}/*.h" "${ROOT}/*.cpp" "${ROOT}/*.inc")
foreach(path IN LISTS sources)
  file(READ "${path}" content)
  if(content MATCHES "D3D11CreateDevice|ID3D11Device|ID2D1(Device|Bitmap)|ID2D1[A-Za-z0-9_]*RenderTarget|Create[A-Za-z0-9_]*RenderTarget|CreateDrawingSurface|CompositionDrawingSurface|DrawTextLayout|DrawGeometry\\(|FillGeometry\\(|BeginDraw\\(|EndDraw\\(|CreateGraphicsDevice|D2D1CreateDevice")
    message(FATAL_ERROR "Pixel rendering API forbidden: ${path}")
  endif()
  if(NOT path MATCHES "/ui/geometry/" AND content MATCHES "ID2D1|D2D1_|D2D1CreateFactory|<d2d1")
    message(FATAL_ERROR "Direct2D escaped geometry layer: ${path}")
  endif()
  if(path MATCHES "/ui/" AND content MATCHES "(^|[^A-Za-z0-9_])(Canvas|TextBlock|Shapes::Path)([^A-Za-z0-9_]|$)|session\\.observe|primary StartButton|shared/display\\.h|shared/native_peer\\.h")
    message(FATAL_ERROR "Legacy XAML renderer or lifecycle gate: ${path}")
  endif()
endforeach()

# Retired source directories must never return.
foreach(dir "ui/shared" "ui/xaml" "unload")
  if(EXISTS "${ROOT}/${dir}")
    message(FATAL_ERROR "Retired source directory: ${dir}")
  endif()
endforeach()
