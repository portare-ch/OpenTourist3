# The macOS application: `cmake --install BUILD --prefix FOLDER` writes
# "FOLDER/Open Tourist 3.app" with the game, its launcher (the bundle's
# executable), their libraries, the Vulkan loader and the drivers found at
# configure time. packaging/macos/README.md describes a release.
set(GT3PC_MACOS_VERSION 0.1.3 CACHE STRING "Version of the macOS application")
set(app "Open Tourist 3.app/Contents")

# The libraries lie in Contents/Frameworks, beside Contents/MacOS.
set_target_properties(gt3pc_vk gt3launcher PROPERTIES INSTALL_RPATH "@executable_path/../Frameworks")
install(TARGETS gt3pc_vk gt3launcher RUNTIME DESTINATION "${app}/MacOS")
install(TARGETS SDL3-shared LIBRARY DESTINATION "${app}/Frameworks" NAMELINK_SKIP)
# (FFmpeg's libraries under the versioned names the executables load, with the files those link to)
foreach(component avformat avcodec avutil swscale swresample)
    install(DIRECTORY "${ff_install}/lib/" DESTINATION "${app}/Frameworks"
        FILES_MATCHING PATTERN "lib${component}.*.dylib" PATTERN pkgconfig EXCLUDE)
endforeach()
install(FILES ${vk_shader_outputs} DESTINATION "${app}/Resources/vulkan-shaders")
install(DIRECTORY "${GT3PC_ROOT}/lang" "${GT3PC_ROOT}/demo" DESTINATION "${app}/Resources")

# The loader under the name the executables ask for, and each driver with the
# manifest the loader reads from the bundle's Resources/vulkan/icd.d.
get_filename_component(vulkan_loader "${Vulkan_LIBRARY}" REALPATH)
install(FILES "${vulkan_loader}" DESTINATION "${app}/Frameworks" RENAME libvulkan.1.dylib
    PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
find_library(GT3PC_KOSMICKRISP_LIBRARY vulkan_kosmickrisp HINTS "$ENV{VULKAN_SDK}/lib"
    DOC "KosmicKrisp, Mesa's Vulkan 1.4 driver for Metal 4 (macOS 26 and later)")
find_library(GT3PC_MOLTENVK_LIBRARY MoltenVK HINTS "$ENV{VULKAN_SDK}/lib"
    DOC "MoltenVK, the Vulkan portability driver for Metal (macOS 14 and 15)")
set(manifests "${CMAKE_BINARY_DIR}/macos-icd")
file(REMOVE_RECURSE "${manifests}")
function(gt3_macos_driver library portability)
    if(NOT library)
        return()
    endif()
    get_filename_component(file "${library}" REALPATH)
    get_filename_component(name "${library}" NAME)
    install(FILES "${file}" DESTINATION "${app}/Frameworks" RENAME "${name}"
        PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    get_filename_component(stem "${library}" NAME_WE)
    file(WRITE "${manifests}/${stem}_icd.json"
        "{\n    \"file_format_version\": \"1.0.0\",\n    \"ICD\": {\n"
        "        \"library_path\": \"../../../Frameworks/${name}\",\n"
        "        \"api_version\": \"1.4.0\"${portability}\n    }\n}\n")
    install(FILES "${manifests}/${stem}_icd.json" DESTINATION "${app}/Resources/vulkan/icd.d")
endfunction()
gt3_macos_driver("${GT3PC_KOSMICKRISP_LIBRARY}" "")
gt3_macos_driver("${GT3PC_MOLTENVK_LIBRARY}" ",\n        \"is_portability_driver\": true")
if(NOT GT3PC_KOSMICKRISP_LIBRARY AND NOT GT3PC_MOLTENVK_LIBRARY)
    message(WARNING "No Vulkan driver was found for the application bundle. Set GT3PC_KOSMICKRISP_LIBRARY or "
        "GT3PC_MOLTENVK_LIBRARY, or the installed game needs a driver of the system's.")
endif()

# The icon, from the project's logo.
set(iconset "${CMAKE_BINARY_DIR}/OpenTourist3.iconset")
set(icon "${CMAKE_BINARY_DIR}/OpenTourist3.icns")
set(icon_commands)
foreach(size 16 32 128 256 512)
    math(EXPR double "${size} * 2")
    list(APPEND icon_commands
        COMMAND sips -z ${size} ${size} "${GT3PC_ROOT}/logo.png" --out "${iconset}/icon_${size}x${size}.png"
        COMMAND sips -z ${double} ${double} "${GT3PC_ROOT}/logo.png" --out "${iconset}/icon_${size}x${size}@2x.png")
endforeach()
add_custom_command(OUTPUT "${icon}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${iconset}"
    ${icon_commands}
    COMMAND iconutil --convert icns --output "${icon}" "${iconset}"
    DEPENDS "${GT3PC_ROOT}/logo.png" VERBATIM)
add_custom_target(gt3_macos_icon ALL DEPENDS "${icon}")
install(FILES "${icon}" DESTINATION "${app}/Resources")
configure_file("${GT3PC_ROOT}/packaging/macos/Info.plist.in" "${CMAKE_BINARY_DIR}/Info.plist" @ONLY)
install(FILES "${CMAKE_BINARY_DIR}/Info.plist" DESTINATION "${app}")

set(GT3PC_SDL3_DIR "${SDL3-source_DIR}")
set(GT3PC_SDL3_VERSION 3.2.26)
include(${GT3PC_ROOT}/cmake/licences.cmake)
gt3pc_licences(gt3pc_vk)
gt3pc_licences(gt3launcher)
set(native_licences "${GT3PC_LICENCES_DIR}/native")
file(MAKE_DIRECTORY "${native_licences}")
configure_file("${freetype-2.13.3_DIR}/docs/FTL.TXT" "${native_licences}/FreeType.txt" COPYONLY)
configure_file("${ffmpeg-7.1.1_DIR}/COPYING.LGPLv2.1" "${native_licences}/FFmpeg.txt" COPYONLY)
file(WRITE "${native_licences}/README.txt"
    "FreeType 2.13.3 uses the FreeType licence. FFmpeg 7.1.1 uses LGPL 2.1 or later.\n"
    "FFmpeg is built as shared libraries without GPL or nonfree components. See cmake/linux-dependencies.cmake for its sources and build options.\n"
    "The Vulkan loader (Khronos, Apache 2.0) and the Vulkan drivers in Contents/Frameworks are unmodified binaries:\n"
    "KosmicKrisp from Mesa (MIT) and MoltenVK (Khronos, Apache 2.0), as far as the build found them.\n")
install(FILES ${GT3PC_LICENCE_OUTPUTS} DESTINATION "${app}/Resources/licences")
install(FILES "${native_licences}/README.txt" "${native_licences}/FreeType.txt" "${native_licences}/FFmpeg.txt"
    DESTINATION "${app}/Resources/licences/native")
install(FILES "${GT3PC_ROOT}/README.md" DESTINATION "${app}/Resources")

# The changed load paths end the linker's signatures: sign the bundle again,
# ad hoc. Only arm64 code is kept of a universal loader or driver.
install(CODE "
    set(bundle \"\${CMAKE_INSTALL_PREFIX}/Open Tourist 3.app\")
    file(GLOB libraries \"\${bundle}/Contents/Frameworks/*.dylib\")
    foreach(library IN LISTS libraries)
        if(NOT IS_SYMLINK \"\${library}\")
            execute_process(COMMAND lipo -archs \"\${library}\" OUTPUT_VARIABLE archs OUTPUT_STRIP_TRAILING_WHITESPACE)
            if(archs MATCHES \" \")
                execute_process(COMMAND lipo -thin arm64 \"\${library}\" -output \"\${library}\" COMMAND_ERROR_IS_FATAL ANY)
            endif()
        endif()
    endforeach()
    execute_process(COMMAND codesign --force --deep --sign - \"\${bundle}\" COMMAND_ERROR_IS_FATAL ANY)
    message(STATUS \"Signed ad hoc: \${bundle}\")
")
