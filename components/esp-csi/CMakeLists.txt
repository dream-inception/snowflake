if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src")
    idf_component_register(SRC_DIRS "src"
                           INCLUDE_DIRS "include"
                           REQUIRES esp_wifi esp_timer)
    target_compile_options(${COMPONENT_LIB} PRIVATE -DLOG_LOCAL_LEVEL=ESP_LOG_DEBUG "-Wno-format")
else()
    idf_component_register(INCLUDE_DIRS "include"
                           REQUIRES esp_wifi esp_timer)
    set(lib_path "${CMAKE_CURRENT_SOURCE_DIR}/lib/${IDF_TARGET}/libesp_csi.a")
    if(EXISTS "${lib_path}")
        add_prebuilt_library(esp_csi_prebuilt "${lib_path}")
        target_link_libraries(${COMPONENT_LIB} INTERFACE esp_csi_prebuilt)
    else()
        message(FATAL_ERROR "esp-csi: prebuilt library not found for ${IDF_TARGET} at ${lib_path}")
    endif()
endif()
