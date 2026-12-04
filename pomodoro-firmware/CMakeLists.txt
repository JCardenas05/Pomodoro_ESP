cmake_minimum_required(VERSION 3.16)

# Credenciales locales (WiFi) fuera de git: secrets.sdkconfig se suma a los defaults si existe.
# Ver secrets.sdkconfig.example. Solo se aplica al generar un sdkconfig nuevo (o cambia los valores con menuconfig).
set(SDKCONFIG_DEFAULTS "sdkconfig.defaults")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/secrets.sdkconfig")
    list(APPEND SDKCONFIG_DEFAULTS "secrets.sdkconfig")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(focus-esp)
