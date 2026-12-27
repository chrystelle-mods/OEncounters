cmake_minimum_required(VERSION 3.21)
message("Using toolchain file ${CMAKE_TOOLCHAIN_FILE}.")

project(
    OEncounters
    VERSION 1.0.0
    DESCRIPTION "OStim encounters: surrender, drunk approaches, jail and tavern."
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

macro(set_from_environment VARIABLE)
    if (NOT DEFINED ${VARIABLE} AND DEFINED ENV{${VARIABLE}})
        set(${VARIABLE} $ENV{${VARIABLE}})
    endif ()
endmacro()
set_from_environment(VCPKG_ROOT)

add_compile_definitions(SKYRIM)

########################################################################################################################
## CommonLibSSE-NG (alandtse/CommonLibVR), from the shared checkout. Override with -DCOMMONLIB_DIR=...
########################################################################################################################
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)  # CommonLib defaults tests ON → would drag in Catch2
set(COMMONLIB_DIR "D:/Development/CommonLibSSE-NG" CACHE PATH "CommonLibSSE-NG source")
add_subdirectory("${COMMONLIB_DIR}" CommonLibSSE EXCLUDE_FROM_ALL)

########################################################################################################################
## Our plugin
########################################################################################################################
set(sources
    src/main.cpp
    src/AnimusLink.cpp
    src/Calm.cpp
    src/Children.cpp
    src/Config.cpp
    src/Courtship.cpp
    src/DrunkApproach.cpp
    src/Drugged.cpp
    src/ForcedScenes.cpp
    src/Hooks.cpp
    src/HubIdle.cpp
    src/InputSink.cpp
    src/JailTavern.cpp
    src/ModEvents.cpp
    src/Offscreen.cpp
    src/PregnancyMods.cpp
    src/OStimBridge.cpp
    src/Papyrus.cpp
    src/SkyrimNetLink.cpp
    src/StressFear.cpp
    src/Strings.cpp
    src/Surrender.cpp
    src/UI.cpp
)

add_library(${PROJECT_NAME} SHARED ${sources})

target_include_directories(${PROJECT_NAME}
    PRIVATE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/extern/OStim>               # vendored OStim plugin interface
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/extern/SKSEMenuFramework>)  # vendored menu header

target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_23)
target_compile_options(${PROJECT_NAME} PRIVATE /Zc:preprocessor)  # required to consume CommonLib headers

find_package(nlohmann_json CONFIG REQUIRED)

target_link_libraries(${PROJECT_NAME} PRIVATE CommonLibSSE::CommonLibSSE nlohmann_json::nlohmann_json)

target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)

########################################################################################################################
## Deploy the DLL (+ PDB) and its Papyrus binding (OEncounters.psc/.pex, the natives in src/Papyrus.cpp) into the
## MO2 mod folder. Everything else (esp, other scripts, translations) lives only in the mod folder; never deploy it
## from here. The SkyrimNet layer in data/SKSE/Plugins/SkyrimNet is committed here too, and copied to the mod folder
## by hand. Compile OEncounters.psc to data/Scripts with houseCARL before building. Override -DOUTPUT_FOLDER=...
########################################################################################################################
set(OUTPUT_FOLDER "C:/Steam/steamapps/common/Skyrim Special Edition/ModOrganizer Data/mods/OEncounters"
    CACHE PATH "Mod folder to deploy the built DLL/PDB + Papyrus binding into")

set(DLL_FOLDER "${OUTPUT_FOLDER}/SKSE/Plugins")
message(STATUS "SKSE plugin output folder: ${DLL_FOLDER}")

add_custom_command(
    TARGET ${PROJECT_NAME}
    POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${DLL_FOLDER}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:${PROJECT_NAME}>" "${DLL_FOLDER}/$<TARGET_FILE_NAME:${PROJECT_NAME}>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_PDB_FILE:${PROJECT_NAME}>" "${DLL_FOLDER}/$<TARGET_PDB_FILE_NAME:${PROJECT_NAME}>"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${OUTPUT_FOLDER}/Scripts" "${OUTPUT_FOLDER}/Source/Scripts"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/data/Scripts/OEncounters.pex" "${OUTPUT_FOLDER}/Scripts/OEncounters.pex"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/data/Source/Scripts/OEncounters.psc" "${OUTPUT_FOLDER}/Source/Scripts/OEncounters.psc"
    VERBATIM)
