idf_component_register(SRC_DIRS "."
                       INCLUDE_DIRS ".")

set(WEB_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/web_front")
spiffs_create_partition_image(www ${WEB_SRC_DIR} FLASH_IN_PROJECT)

target_compile_options(${COMPONENT_LIB} PRIVATE "-Wno-format")
