# Geometry is the sole native D2D boundary. No device/bitmap/render target
# API or graphics interop is allowed anywhere in production sources.
file(GLOB_RECURSE sources "${ROOT}/*.h" "${ROOT}/*.cpp" "${ROOT}/*.inc")
foreach(path IN LISTS sources)
  file(READ "${path}" content)
  if(content MATCHES "D3D11CreateDevice|ID3D11Device|ID2D1(Device|RenderTarget|Bitmap)|CreateDrawingSurface|CompositionDrawingSurface|DrawTextLayout|CreateGraphicsDevice|D2D1CreateDevice")
    message(FATAL_ERROR "Pixel rendering API forbidden: ${path}")
  endif()
  if(NOT path MATCHES "/ui/geometry/" AND content MATCHES "ID2D1|D2D1_|D2D1CreateFactory|<d2d1")
    message(FATAL_ERROR "Direct2D escaped geometry layer: ${path}")
  endif()
endforeach()
