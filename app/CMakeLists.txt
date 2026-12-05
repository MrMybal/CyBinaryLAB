option(CYBINARYLAB_APP_WITH_CHAT "Build the standalone application's AI chat" ${CYBINARYLAB_BUILD_APP})
if(CYBINARYLAB_BUILD_APP)
if(NOT EXISTS "${CYBINARYLAB_UI_CYUI_SOURCE_DIR}/third_party/imgui-sdl3/imgui_impl_sdl3.cpp")
    message(FATAL_ERROR "The standalone app needs CYBINARYLAB_UI_CYUI_SOURCE_DIR for the CyUI sources and ImGui SDL3 backends")
endif()
if(CYBINARYLAB_APP_WITH_CHAT AND NOT TARGET CyUI::Core)
    function(cybinarylab_add_chat_cyui)
        set(CYUI_MODULES DocumentViews HexView)
        set(CYUI_BUILD_DEMO OFF)
        set(CYUI_BUILD_MARKDOWN_DEMO OFF)
        set(CYUI_BUILD_PORTABLE_DEMO OFF)
        set(CYUI_BUILD_AUDIO OFF)
        set(CYUI_BUILD_GALLERY OFF)
        set(CYUI_BUILD_TESTS OFF)
        set(CYUI_BUILD_WEB_CEF OFF)
        add_subdirectory("${CYBINARYLAB_UI_CYUI_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/cyui" EXCLUDE_FROM_ALL)
    endfunction()
    cybinarylab_add_chat_cyui()
endif()
if(CYBINARYLAB_APP_WITH_CHAT AND NOT TARGET CyUI::DocumentViews)
    message(FATAL_ERROR "Enable DocumentViews in the host's CYUI_MODULES for the CyBinaryLab chat")
endif()
if(NOT TARGET CyBinaryLab::UI)
    add_subdirectory("${PROJECT_SOURCE_DIR}/ui" "${CMAKE_CURRENT_BINARY_DIR}/ui")
endif()

set(CYBINARYLAB_APP_SDL_SOURCE_DIR "" CACHE PATH "Optional SDL 3.4+ source tree instead of an installed package")
if(NOT TARGET SDL3::SDL3)
    if(CYBINARYLAB_APP_SDL_SOURCE_DIR)
        function(cybinarylab_add_sdl)
            set(SDL_STATIC ON)
            set(SDL_SHARED OFF)
            set(SDL_TESTS OFF)
            set(SDL_TEST_LIBRARY OFF)
            set(SDL_EXAMPLES OFF)
            add_subdirectory("${CYBINARYLAB_APP_SDL_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/sdl" EXCLUDE_FROM_ALL)
            if(MSVC)
                # SDL assertions use absolute __FILE__ paths with this compiler.
                target_compile_definitions(SDL3-static PRIVATE SDL_FILE="SDL")
            endif()
        endfunction()
        cybinarylab_add_sdl()
    else()
        find_package(SDL3 3.4 CONFIG REQUIRED)
    endif()
endif()
set(cybinarylab_sdl SDL3::SDL3)
if(TARGET SDL3::SDL3-static)
    set(cybinarylab_sdl SDL3::SDL3-static)
endif()

endif() # desktop dependencies
find_package(CyToolsCommunication 0.15.0...<0.16 CONFIG REQUIRED)
if(CYBINARYLAB_APP_WITH_CHAT)
    # This is the provider UI component of the SDK selected by CyToolsCommunication.
    find_package(CyMCPSDK 0.8.0 CONFIG REQUIRED COMPONENTS ChatUI)
endif()

set(CYBINARYLAB_APP_CYTOOLS_SOURCE_DIR "" CACHE PATH "CyToolsCore 0.15.x checkout for the portable schemas and notices")
set(cytools_schema_dir "${CYBINARYLAB_APP_CYTOOLS_SOURCE_DIR}/cytools_core/schemas")
if(NOT EXISTS "${cytools_schema_dir}/request.schema.json" OR NOT EXISTS "${cytools_schema_dir}/job.schema.json"
    OR NOT EXISTS "${CYBINARYLAB_APP_CYTOOLS_SOURCE_DIR}/LICENCES/SOURCES.txt")
    message(FATAL_ERROR "Set CYBINARYLAB_APP_CYTOOLS_SOURCE_DIR to the CyToolsCore 0.15.x checkout matching the native package")
endif()

function(cybinarylab_embed_cytools_schema name)
    set(schema "${cytools_schema_dir}/${name}.schema.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${schema}")
    file(READ "${schema}" content)
    string(LENGTH "${content}" length)
    set(offset 0)
    set(chunks "")
    while(offset LESS length)
        string(SUBSTRING "${content}" ${offset} 8000 part)
        string(APPEND chunks "    R\"CBL_SCHEMA(${part})CBL_SCHEMA\",\n")
        math(EXPR offset "${offset} + 8000")
    endwhile()
    set(cytools_${name}_chunks "${chunks}" PARENT_SCOPE)
endfunction()
cybinarylab_embed_cytools_schema(request)
cybinarylab_embed_cytools_schema(job)
configure_file(cytools_schemas.hpp.in generated/cytools_schemas.hpp @ONLY)

add_library(CyBinaryLabEvidenceMcp STATIC src/evidence_communication.cpp)
target_link_libraries(CyBinaryLabEvidenceMcp PUBLIC CyBinaryLabAgent CyTools::Communication)
target_include_directories(CyBinaryLabEvidenceMcp PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(CyBinaryLabEvidenceMcp PRIVATE CYBINARYLAB_APP_VERSION="${PROJECT_VERSION}")
set_target_properties(CyBinaryLabEvidenceMcp PROPERTIES CXX_EXTENSIONS OFF)
if(MSVC)
    target_compile_options(CyBinaryLabEvidenceMcp PRIVATE /W4 /utf-8)
else()
    target_compile_options(CyBinaryLabEvidenceMcp PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(CYBINARYLAB_APP_WITH_CHAT)
    add_library(CyBinaryLabEvidenceChat STATIC src/evidence_chat.cpp src/chat_history.cpp)
    target_link_libraries(CyBinaryLabEvidenceChat PUBLIC CyBinaryLabEvidenceMcp CyBinaryLab::UI CyMCP::ChatUI)
    set_target_properties(CyBinaryLabEvidenceChat PROPERTIES CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(CyBinaryLabEvidenceChat PRIVATE /W4 /utf-8)
    else()
        target_compile_options(CyBinaryLabEvidenceChat PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

if(CYBINARYLAB_BUILD_APP)
set(backends "${CYBINARYLAB_UI_CYUI_SOURCE_DIR}/third_party/imgui-sdl3")
option(CYBINARYLAB_INSTALLER_AUTO_CHECK "Automatically check the CyInstaller distribution feed in managed installations" OFF)
function(cybinarylab_desktop target)
    add_executable(${target} WIN32 src/main.cpp src/session.cpp src/case_file.cpp src/update_service.cpp
        "${backends}/imgui_impl_sdl3.cpp" "${backends}/imgui_impl_sdlrenderer3.cpp")
    target_include_directories(${target} PRIVATE "${backends}")
    target_link_libraries(${target} PRIVATE CyBinaryLab::UI ${cybinarylab_sdl} CyTools::Communication CyMCP::Insight)
    target_compile_definitions(${target} PRIVATE CYBINARYLAB_APP_VERSION="${PROJECT_VERSION}"
        CYBINARYLAB_INSTALLER_AUTO_CHECK=$<BOOL:${CYBINARYLAB_INSTALLER_AUTO_CHECK}>)
    if(WIN32)
        target_link_libraries(${target} PRIVATE CyMCP::Platform)
    endif()
    if(CYBINARYLAB_APP_WITH_CHAT)
        target_link_libraries(${target} PRIVATE CyBinaryLabEvidenceChat)
        target_compile_definitions(${target} PRIVATE CYBINARYLAB_APP_WITH_CHAT)
    endif()
endfunction()
cybinarylab_desktop(CyBinaryLabApp)
set_target_properties(CyBinaryLabApp PROPERTIES OUTPUT_NAME CyBinaryLab)
# The PRONOM catalogue next to the executable, as installed in bin/pronom.
add_custom_target(CyBinaryLabPronom
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${PROJECT_SOURCE_DIR}/data/pronom"
        "$<TARGET_FILE_DIR:CyBinaryLabApp>/pronom"
    VERBATIM)
add_dependencies(CyBinaryLabApp CyBinaryLabPronom)
endif()

add_executable(CyBinaryLabMcp src/mcp_main.cpp)
target_link_libraries(CyBinaryLabMcp PRIVATE CyBinaryLabEvidenceMcp)
set_target_properties(CyBinaryLabMcp PROPERTIES OUTPUT_NAME cybinarylab-mcp CXX_EXTENSIONS OFF)
add_custom_target(CyBinaryLabAgentDocumentation
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${PROJECT_SOURCE_DIR}/Documentation"
        "$<TARGET_FILE_DIR:CyBinaryLabMcp>/Documentation"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:CyBinaryLabMcp>/agent"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/AgentGuide.md"
        "$<TARGET_FILE_DIR:CyBinaryLabMcp>/agent/AgentGuide.md"
    VERBATIM)
add_dependencies(CyBinaryLabMcp CyBinaryLabAgentDocumentation)
if(TARGET CyBinaryLabApp)
    add_dependencies(CyBinaryLabApp CyBinaryLabAgentDocumentation)
endif()
if(MINGW)
    target_link_options(CyBinaryLabMcp PRIVATE -municode)
endif()

set(app_targets CyBinaryLabMcp)
if(CYBINARYLAB_BUILD_APP)
    list(APPEND app_targets CyBinaryLabApp)
endif()
if(CYBINARYLAB_BUILD_TESTS AND CYBINARYLAB_BUILD_APP)
    cybinarylab_desktop(CyBinaryLabDesktopSmoke)
    target_compile_definitions(CyBinaryLabDesktopSmoke PRIVATE CYBINARYLAB_DESKTOP_SMOKE)
    list(APPEND app_targets CyBinaryLabDesktopSmoke)
    add_test(NAME CyBinaryLabDesktopSmoke COMMAND CyBinaryLabDesktopSmoke
        "${PROJECT_SOURCE_DIR}/tests/corpus/formats/documents.zip"
        "${PROJECT_SOURCE_DIR}/tests/fixtures/executable/sample-pe.bin")
    set_tests_properties(CyBinaryLabDesktopSmoke PROPERTIES TIMEOUT 30
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_RENDER_DRIVER=software;CYBINARYLAB_SMOKE_REPORT=${CMAKE_CURRENT_BINARY_DIR}/smoke-report.html")
endif()

foreach(target IN LISTS app_targets)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    if(WIN32)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" "-Dfiles=$<TARGET_RUNTIME_DLLS:${target}>"
                "-Ddestination=$<TARGET_FILE_DIR:${target}>" -P "${CMAKE_CURRENT_SOURCE_DIR}/runtime.cmake"
            VERBATIM)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set_target_properties(${target} PROPERTIES INSTALL_RPATH "$ORIGIN")
    endif()
endforeach()

install(TARGETS CyBinaryLabMcp RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
if(CYBINARYLAB_BUILD_APP)
    install(TARGETS CyBinaryLabApp RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()
install(DIRECTORY "${PROJECT_SOURCE_DIR}/Documentation/" DESTINATION "${CMAKE_INSTALL_BINDIR}/Documentation")
install(DIRECTORY "${PROJECT_SOURCE_DIR}/data/pronom/" DESTINATION "${CMAKE_INSTALL_BINDIR}/pronom")
if(WIN32)
    install(FILES $<TARGET_RUNTIME_DLLS:CyBinaryLabMcp>
        DESTINATION "${CMAKE_INSTALL_BINDIR}")
    if(CYBINARYLAB_BUILD_APP)
        install(FILES $<TARGET_RUNTIME_DLLS:CyBinaryLabApp> DESTINATION "${CMAKE_INSTALL_BINDIR}")
    endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(IMPORTED_RUNTIME_ARTIFACTS CyTools::Communication LIBRARY DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

set(notices "LICENCES")
install(DIRECTORY "${CYBINARYLAB_APP_CYTOOLS_SOURCE_DIR}/LICENCES/" DESTINATION "${notices}")
install(FILES "${CYBINARYLAB_APP_CYTOOLS_SOURCE_DIR}/LICENSE"
    DESTINATION "${notices}" RENAME CyToolsCore-MIT.txt)
install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" DESTINATION "${notices}" RENAME CyBinaryLab-MIT.txt)
if(CYBINARYLAB_BUILD_APP)
install(FILES "${CYBINARYLAB_UI_CYUI_SOURCE_DIR}/LICENSE" DESTINATION "${notices}" RENAME CyUI-MIT.txt)
install(FILES "${CYBINARYLAB_UI_CYUI_SOURCE_DIR}/third_party/imgui/LICENSE.txt"
    DESTINATION "${notices}" RENAME DearImGui-MIT.txt)
install(FILES "${CYBINARYLAB_UI_CYUI_SOURCE_DIR}/third_party/jetbrains-mono/OFL.txt"
    DESTINATION "${notices}" RENAME JetBrainsMono-OFL.txt)
install(FILES "${CYBINARYLAB_UI_CYUI_SOURCE_DIR}/examples/markdown/SDL-LICENSE.txt"
    DESTINATION "${notices}" RENAME SDL-zlib.txt)
endif()
if(CYBINARYLAB_APP_WITH_CHAT)
    foreach(notice IN ITEMS md4c/LICENSE.md lexilla/License.txt scintilla/License.txt SciTE-Properties-License.txt)
        string(REPLACE "/" "-" filename "${notice}")
        install(FILES "${CYBINARYLAB_UI_CYUI_SOURCE_DIR}/third_party/${notice}"
            DESTINATION "${notices}" RENAME "${filename}")
    endforeach()
endif()
install(FILES README.md DESTINATION "${CMAKE_INSTALL_DATADIR}/CyBinaryLab/app")
install(FILES AgentGuide.md gateway.example.json DESTINATION "${CMAKE_INSTALL_BINDIR}/agent")
# These notices come from the same installed SDK as the linked components.
get_filename_component(cybinarylab_sdk_prefix "${CyMCPSDK_DIR}/../../.." ABSOLUTE)
if(CYBINARYLAB_WITH_CODE_MODE)
    install(FILES "${cybinarylab_sdk_prefix}/share/CyMCPSDK/licenses/QuickJS-NG-MIT.txt"
        DESTINATION "${notices}")
endif()
if(CyMCPSDK_INSIGHT_ENABLED)
    install(FILES "${cybinarylab_sdk_prefix}/share/CyMCPSDK/licenses/CyInsightLib-MIT.txt"
        DESTINATION "${notices}")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        install(IMPORTED_RUNTIME_ARTIFACTS CyInsightLib::CyInsightLib LIBRARY DESTINATION "${CMAKE_INSTALL_BINDIR}")
    endif()
endif()

if(CYBINARYLAB_BUILD_TESTS)
    find_package(Python3 QUIET COMPONENTS Interpreter)
    add_executable(CyBinaryLabStorageTests tests/storage_paths.cpp)
    target_include_directories(CyBinaryLabStorageTests PRIVATE src)
    target_link_libraries(CyBinaryLabStorageTests PRIVATE CyMCP::Core)
    add_test(NAME CyBinaryLabStorageTests COMMAND CyBinaryLabStorageTests)
    if(Python3_Interpreter_FOUND)
        add_test(NAME CyBinaryLabMcpStdio COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/mcp_stdio.py" "$<TARGET_FILE:CyBinaryLabMcp>"
            "${PROJECT_SOURCE_DIR}/tests/fixtures/executable/sample-pe.bin")
        set_tests_properties(CyBinaryLabMcpStdio PROPERTIES TIMEOUT 30)
        if(CYBINARYLAB_WITH_CODE_MODE)
            set(cybinarylab_default_mode on)
        else()
            set(cybinarylab_default_mode off)
        endif()
        add_test(NAME CyBinaryLabMcpDefaults COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/mcp_stdio.py" "$<TARGET_FILE:CyBinaryLabMcp>"
            "${PROJECT_SOURCE_DIR}/tests/fixtures/executable/sample-pe.bin" defaults-${cybinarylab_default_mode})
        set_tests_properties(CyBinaryLabMcpDefaults PROPERTIES TIMEOUT 30)
        add_test(NAME CyBinaryLabMcpGateway COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/mcp_stdio.py" "$<TARGET_FILE:CyBinaryLabMcp>"
            "${PROJECT_SOURCE_DIR}/tests/fixtures/executable/sample-pe.bin" gateway "$<TARGET_FILE:CyBinaryLabAgentTests>")
        set_tests_properties(CyBinaryLabMcpGateway PROPERTIES TIMEOUT 30)
        if(CYBINARYLAB_WITH_CODE_MODE)
            add_test(NAME CyBinaryLabMcpCodeMode COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/mcp_stdio.py" "$<TARGET_FILE:CyBinaryLabMcp>"
                "${PROJECT_SOURCE_DIR}/tests/fixtures/executable/sample-pe.bin" code "$<TARGET_FILE:CyBinaryLabAgentTests>")
            set_tests_properties(CyBinaryLabMcpCodeMode PROPERTIES TIMEOUT 30)
        endif()
        if(CYBINARYLAB_APP_WITH_CHAT)
            add_executable(CyBinaryLabChatProbe tests/chat_probe.cpp src/session.cpp)
            target_include_directories(CyBinaryLabChatProbe PRIVATE src)
            target_link_libraries(CyBinaryLabChatProbe PRIVATE CyBinaryLabEvidenceChat)
            if(WIN32)
                add_custom_command(TARGET CyBinaryLabChatProbe POST_BUILD
                    COMMAND "${CMAKE_COMMAND}" "-Dfiles=$<TARGET_RUNTIME_DLLS:CyBinaryLabChatProbe>"
                        "-Ddestination=$<TARGET_FILE_DIR:CyBinaryLabChatProbe>" -P "${CMAKE_CURRENT_SOURCE_DIR}/runtime.cmake"
                    VERBATIM)
            endif()
            add_test(NAME CyBinaryLabChatMcp COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/chat_mcp.py" "$<TARGET_FILE:CyBinaryLabChatProbe>"
                "${PROJECT_SOURCE_DIR}/tests/fixtures/executable/sample-pe.bin")
            set_tests_properties(CyBinaryLabChatMcp PROPERTIES TIMEOUT 40)
            if(CYBINARYLAB_WITH_CODE_MODE)
                file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/code-mode-tests.json" "{\"codeMode\":true}\n")
                add_test(NAME CyBinaryLabChatCodeMode COMMAND "${Python3_EXECUTABLE}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/tests/chat_mcp.py" "$<TARGET_FILE:CyBinaryLabChatProbe>"
                    "${PROJECT_SOURCE_DIR}/tests/fixtures/executable/sample-pe.bin")
                set_tests_properties(CyBinaryLabChatCodeMode PROPERTIES TIMEOUT 40
                    ENVIRONMENT "CYBINARYLAB_GATEWAY_CONFIG=${CMAKE_CURRENT_BINARY_DIR}/code-mode-tests.json")
            endif()
        endif()
    endif()
endif()
