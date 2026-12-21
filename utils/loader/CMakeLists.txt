# Embeddable ELF loader

option(DISABLE_IOPRP "Disable support for loading IOPRP images" ON)

# Source file order matters
set(SOURCES
    src/ee_exception_l2.S
    src/egsm.c
    src/ps2logo.c
    src/kram.c
    src/loader.c
)

if(DISABLE_IOPRP)
  message(NOTICE "ELF Loader IOPRP support will be disabled")
  add_compile_definitions(DISABLE_IOPRP)
endif()

add_executable(loader ${SOURCES})
target_include_directories(loader PRIVATE
    include
    $ENV{PS2SDK}/ee/include
    $ENV{PS2SDK}/common/include
)

target_compile_options(loader PRIVATE
    -Os
    -G0
    -Wall
    -fdata-sections
    -ffunction-sections
)

# Use custom linker script
target_link_options(loader PRIVATE
    -T${CMAKE_CURRENT_SOURCE_DIR}/linkfile
)

link_newlib_nano(loader
    fileXio
    iopreboot
    patches
    kernel
    cdvd
    cglue
    pthread
    pthreadglue
)

set_target_properties(loader PROPERTIES
    LINK_FLAGS "-Wl,--gc-sections -s"
    OUTPUT_NAME "loader"
    RUNTIME_OUTPUT_NAME "loader.elf"
)

target_sources(loader PRIVATE ${egsm_source})
target_compile_definitions(loader PRIVATE EGSM_BIN_SIZE)
