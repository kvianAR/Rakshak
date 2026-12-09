# SPDX-License-Identifier: BSD-3-Clause
find_program(RAKSHAK_GO_EXECUTABLE NAMES go HINTS /opt/homebrew/bin /usr/local/go/bin REQUIRED)
set(RAKSHAK_TAILNET_BINARY "${CMAKE_CURRENT_BINARY_DIR}/rakshak-tailnet")
set(RAKSHAK_TAILNET_ARCH arm64)
if(CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64")
    set(RAKSHAK_TAILNET_ARCH amd64)
elseif(NOT CMAKE_OSX_ARCHITECTURES AND CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
    set(RAKSHAK_TAILNET_ARCH amd64)
elseif(CMAKE_OSX_ARCHITECTURES MATCHES ";")
    message(FATAL_ERROR "Build the Rakshak private network helper for one macOS architecture at a time")
endif()

add_custom_command(
    OUTPUT "${RAKSHAK_TAILNET_BINARY}"
    COMMAND "${CMAKE_COMMAND}" -E env GOOS=darwin GOARCH=${RAKSHAK_TAILNET_ARCH}
        "${RAKSHAK_GO_EXECUTABLE}" build -mod=readonly -trimpath
        "$<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>:-ldflags=-s -w>"
        -o "${RAKSHAK_TAILNET_BINARY}" .
    DEPENDS CMakeLists.txt main.go go.mod go.sum
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMAND_EXPAND_LISTS
    VERBATIM
)
add_custom_target(rakshak-tailnet-helper ALL DEPENDS "${RAKSHAK_TAILNET_BINARY}")
install(PROGRAMS "${RAKSHAK_TAILNET_BINARY}" DESTINATION "Applications/KDE/KDE Connect.app/Contents/MacOS")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/THIRD-PARTY-LICENSES.txt"
    DESTINATION "Applications/KDE/KDE Connect.app/Contents/Resources/licenses/RakshakTailnet")

set(RAKSHAK_RELAY_BINARY "${CMAKE_CURRENT_BINARY_DIR}/rakshak-relay")
add_custom_command(
    OUTPUT "${RAKSHAK_RELAY_BINARY}"
    COMMAND "${CMAKE_COMMAND}" -E env GOOS=darwin GOARCH=${RAKSHAK_TAILNET_ARCH}
        "${RAKSHAK_GO_EXECUTABLE}" build -mod=readonly -trimpath
        "$<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>,$<CONFIG:MinSizeRel>>:-ldflags=-s -w>"
        -o "${RAKSHAK_RELAY_BINARY}" ./relay
    DEPENDS CMakeLists.txt go.mod go.sum relay/main.go relay/protocol.go relay/server.go
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMAND_EXPAND_LISTS
    VERBATIM
)
add_custom_target(rakshak-relay-helper ALL DEPENDS "${RAKSHAK_RELAY_BINARY}")
install(PROGRAMS "${RAKSHAK_RELAY_BINARY}" DESTINATION "Applications/KDE/KDE Connect.app/Contents/MacOS")
