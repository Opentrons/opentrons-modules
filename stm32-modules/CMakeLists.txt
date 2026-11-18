# All modules that use STM32 should have their subdirs added here

if (${CMAKE_CROSSCOMPILING})
    find_package(CrossGCC)
    find_package(OpenOCD)
    find_package(GDBSVDTools)

    option(ENABLE_ASSERTIONS
        "If this option is enabled, the firmware will include locking assertions")

    if(ENABLE_ASSERTIONS)
        # Enable assertions for all stm32 targets
        add_definitions(-DASSERTIONS_ENABLED)
    endif()

    function(add_coverage TARGET)
    endfunction()

    function(coverage_evaluate)
    endfunction()
else()
    find_package(Boost 1.71.0)
    find_package(codecov)

    # We can safely ignore test code and stm32-tools imports
    list(APPEND LCOV_REMOVE_PATTERNS
        "'${PROJECT_SOURCE_DIR}/stm32-tools/*'"
        "'${PROJECT_SOURCE_DIR}/**/tests/*.cpp'"
        "'${PROJECT_SOURCE_DIR}/*/putchar.c'")
endif()

find_package(Clang)
find_package(MpalandPrintf)
find_package(Python COMPONENTS Interpreter REQUIRED)

# detect virtualenv and set Pip args accordingly
if(DEFINED ENV{VIRTUAL_ENV})
  set(_pip_args)
else()
  set(_pip_args "--user")
endif()
# install script/requirements.txt dependencies
execute_process(COMMAND
    ${Python_EXECUTABLE} -m pip install ${_pip_args} -r
    ${CMAKE_SOURCE_DIR}/scripts/requirements.txt
    )

add_subdirectory(common)
add_subdirectory(reference-module)
add_subdirectory(liquid-height-tracker-module)
add_subdirectory(heater-shaker)
add_subdirectory(thermocycler-gen2)
add_subdirectory(tempdeck-gen3)
add_subdirectory(flex-stacker)
add_subdirectory(incubator-poc)
add_subdirectory(vacuum-module)
add_subdirectory(plate-hotel)

coverage_evaluate()
