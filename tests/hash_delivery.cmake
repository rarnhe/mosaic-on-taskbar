foreach(name MosaicTaskbar.exe MosaicTaskbarDiagnos.exe)
  file(SHA256 "${DELIVERY_DIR}/${name}" digest)
  file(WRITE "${DELIVERY_DIR}/${name}.sha256" "${digest}  ${name}\n")
endforeach()
