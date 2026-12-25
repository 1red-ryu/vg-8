# The rendered pictures as binary data. vg8_art: the VG-8 itself. vg8_art_module: the plain case of the small plugins.
if(TARGET vg8_art_module)
    return()
endif()
file(GLOB VG8_ART CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/assets/classic-*" "${CMAKE_CURRENT_LIST_DIR}/assets/mouse-*" "${CMAKE_CURRENT_LIST_DIR}/assets/pedals-*")
file(GLOB VG8_ART_MODULE CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/assets/module-*")
juce_add_binary_data(vg8_art HEADER_NAME "Vg8Art.h" NAMESPACE Vg8Art SOURCES ${VG8_ART})
juce_add_binary_data(vg8_art_module HEADER_NAME "Vg8ArtModule.h" NAMESPACE Vg8ArtModule SOURCES ${VG8_ART_MODULE})
