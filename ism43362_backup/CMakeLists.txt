# ism43362_backup: the B-L475E-IOT01A as a passthrough from the ST-LINK's virtual
# COM port to its Wi-Fi module's ROM bootloader, to read the module's firmware
# for a backup. Bare metal, registers only. See README.md.
#
#   cmake -S . -B build -G "Unix Makefiles"     (or -G Ninja; not Visual Studio)
#   cmake --build build
#   -> build/ism43362_backup.bin (drag it onto the board's DIS_L4IOT drive), .elf, .hex, .map
#
# Options:
#   -DBACKUP_BAUD=115200      both sides' baud rate (the ROM bootloader detects it; 115200 at most)
#   -DHOST_8N1=OFF            ON: the PC's side is 8N1 (stm32flash -m 8n1); the module's stays 8E1
#   -DSTM32CUBE_L4_DIR=...    the STM32Cube_FW_L4_V1.x.y folder (default: the newest in
#                             ~/STM32Cube/Repository), or its parts:
#   -DSTM32_CMSIS_DIR=...     CMSIS (Include/ with core_cm4.h)
#   -DSTM32_DEVICE_DIR=...    cmsis_device_l4 (Include/, Source/Templates/)
cmake_minimum_required(VERSION 3.20)

if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/arm-none-eabi.cmake")
endif()

project(ism43362_backup C ASM)

set(BACKUP_BAUD 115200 CACHE STRING "Baud rate on both sides")
option(HOST_8N1 "The PC's side 8N1 instead of 8E1" OFF)
if(NOT BACKUP_BAUD MATCHES "^[0-9]+$" OR BACKUP_BAUD GREATER 115200 OR BACKUP_BAUD LESS 1200)
    message(FATAL_ERROR "BACKUP_BAUD is 1200..115200, not \"${BACKUP_BAUD}\"")
endif()

# --- ST's files: the device header, startup and system file only (no HAL) ---------
set(STM32CUBE_L4_DIR "" CACHE PATH "STM32CubeL4 firmware package (STM32Cube_FW_L4_V1.x.y)")
set(_l4 "${STM32CUBE_L4_DIR}")
if(_l4 STREQUAL "")
    set(_found "")
    foreach(_home "$ENV{HOME}" "$ENV{USERPROFILE}")
        if(NOT _home STREQUAL "")
            file(TO_CMAKE_PATH "${_home}" _home)
            file(GLOB _pkgs LIST_DIRECTORIES true "${_home}/STM32Cube/Repository/STM32Cube_FW_L4_V*")
            foreach(_p ${_pkgs})
                if(IS_DIRECTORY "${_p}" AND EXISTS "${_p}/Drivers/CMSIS/Device/ST/STM32L4xx/Include/stm32l475xx.h")
                    list(APPEND _found "${_p}")
                endif()
            endforeach()
        endif()
    endforeach()
    if(_found)
        list(SORT _found COMPARE NATURAL ORDER DESCENDING)
        list(GET _found 0 _l4)
    endif()
endif()
foreach(_v STM32_CMSIS_DIR STM32_DEVICE_DIR)
    set(${_v} "${${_v}}" CACHE PATH "")
endforeach()
if(STM32_CMSIS_DIR STREQUAL "")
    set(STM32_CMSIS_DIR "${_l4}/Drivers/CMSIS")
endif()
if(STM32_DEVICE_DIR STREQUAL "")
    set(STM32_DEVICE_DIR "${STM32_CMSIS_DIR}/Device/ST/STM32L4xx")
endif()
if(NOT EXISTS "${STM32_DEVICE_DIR}/Include/stm32l475xx.h")
    message(FATAL_ERROR "cmsis_device_l4 not found at \"${STM32_DEVICE_DIR}\": install the STM32Cube MCU "
        "Package for STM32L4 or give -DSTM32CUBE_L4_DIR=... (or -DSTM32_DEVICE_DIR=...)")
endif()
if(NOT EXISTS "${STM32_CMSIS_DIR}/Include/core_cm4.h")
    message(FATAL_ERROR "CMSIS (core_cm4.h) not found at \"${STM32_CMSIS_DIR}/Include\"")
endif()

set(CPU_FLAGS -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard)
set(DEFS STM32L475xx BACKUP_BAUD=${BACKUP_BAUD}u HOST_8N1=$<BOOL:${HOST_8N1}>)
set(INCS "${CMAKE_CURRENT_SOURCE_DIR}/Inc" "${STM32_DEVICE_DIR}/Include" "${STM32_CMSIS_DIR}/Include")

add_library(backup_vendor STATIC
    "${STM32_DEVICE_DIR}/Source/Templates/system_stm32l4xx.c"
    "${STM32_DEVICE_DIR}/Source/Templates/gcc/startup_stm32l475xx.s")
target_include_directories(backup_vendor PRIVATE ${INCS})
target_compile_definitions(backup_vendor PRIVATE ${DEFS})
target_compile_options(backup_vendor PRIVATE ${CPU_FLAGS} -Os -g -ffunction-sections -fdata-sections -w)

add_executable(ism43362_backup Src/main.c Src/relay.c Src/syscalls.c)
set_target_properties(ism43362_backup PROPERTIES SUFFIX ".elf" C_STANDARD 11 C_EXTENSIONS ON)
target_include_directories(ism43362_backup PRIVATE ${INCS})
target_compile_definitions(ism43362_backup PRIVATE ${DEFS})
target_compile_options(ism43362_backup PRIVATE ${CPU_FLAGS} -Os -g -ffunction-sections -fdata-sections
    -Wall -Wextra)
target_link_libraries(ism43362_backup PRIVATE backup_vendor)
target_link_options(ism43362_backup PRIVATE ${CPU_FLAGS} -T "${CMAKE_CURRENT_SOURCE_DIR}/STM32L475VGTX_FLASH.ld"
    --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections -Wl,-Map=ism43362_backup.map
    -Wl,--print-memory-usage)

add_custom_command(TARGET ism43362_backup POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary ism43362_backup.elf ism43362_backup.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex ism43362_backup.elf ism43362_backup.hex
    COMMAND ${CMAKE_SIZE} ism43362_backup.elf)
