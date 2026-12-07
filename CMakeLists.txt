cmake_minimum_required(VERSION 3.19)
project(TankTroubleServer VERSION 0.1.0 LANGUAGES CXX)

# The pinned libraries rely on debug assertions in their event loops.
set(CMAKE_BUILD_TYPE "Debug")
set(CMAKE_CXX_STANDARD 17)

set(TankTroubleServer_SRC main.cc
        ev/ev/utils/ThreadPool.cc
        server/Server.cc
        server/Manager.cc
        protocol/Codec.cc)

add_library(tank_game STATIC
        server/GameRoom.cc
        game/util/IdManager.cc
        game/util/Math.cc
        game/util/Vec.cc
        game/Object.cc
        game/Tank.cc
        game/Shell.cc
        game/Block.cc
        game/Maze.cc)

target_include_directories(tank_game PUBLIC
        ${CMAKE_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/ev
        ${CMAKE_SOURCE_DIR}/ev/ev)

set(SPDLOGD ${CMAKE_SOURCE_DIR}/tinyorm/tinyorm/mysql4cpp/spdlog/lib)
set(EV ${CMAKE_BINARY_DIR}/ev/ev)

set(EV_LIB reactor net pthread)
set(TINYORM_LIB spdlog mysql4cpp mysqlclient nlohmann_json::nlohmann_json)

add_subdirectory(tinyorm/tinyorm EXCLUDE_FROM_ALL)
add_subdirectory(ev EXCLUDE_FROM_ALL)

# The pinned ev revision uses these standard declarations without including their headers.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(reactor PRIVATE -includealgorithm -includecstdint)
    target_compile_options(net PRIVATE -includealgorithm -includecstdint)
endif()

link_directories(${SPDLOGD} ${EV})

add_executable(TankTroubleServer ${TankTroubleServer_SRC})

set_target_properties(TankTroubleServer PROPERTIES OUTPUT_NAME tanktrouble-server)
add_custom_command(TARGET TankTroubleServer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E create_symlink "$<TARGET_FILE_NAME:TankTroubleServer>"
            "$<TARGET_FILE_DIR:TankTroubleServer>/TankTroubleServer")
include(GNUInstallDirs)
file(RELATIVE_PATH server_data_dir "${CMAKE_INSTALL_FULL_BINDIR}"
     "${CMAKE_INSTALL_FULL_DATADIR}/tanktrouble-server")
target_compile_definitions(TankTroubleServer PRIVATE
    TANKTROUBLE_DATA_DIR="${server_data_dir}" TANKTROUBLE_VERSION="${PROJECT_VERSION}")
target_link_libraries(TankTroubleServer tank_game ${EV_LIB} ${TINYORM_LIB})

target_include_directories(TankTroubleServer PUBLIC
        ${CMAKE_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/tinyorm
        ${CMAKE_SOURCE_DIR}/ev
        ${CMAKE_SOURCE_DIR}/ev/ev
    )

include(CTest)
if(BUILD_TESTING)
    add_test(NAME server_version COMMAND TankTroubleServer --version)
    set_tests_properties(server_version PROPERTIES PASS_REGULAR_EXPRESSION "tanktrouble-server ${PROJECT_VERSION}")
    add_executable(online_round_test tests/online_round.cc)
    target_link_libraries(online_round_test PRIVATE tank_game)
    add_test(NAME online_round COMMAND online_round_test)
    add_executable(wall_steering_test tests/wall_steering.cc)
    target_link_libraries(wall_steering_test PRIVATE tank_game)
    add_test(NAME wall_steering COMMAND wall_steering_test)
    find_package(Threads REQUIRED)
    add_executable(room_spawns_test tests/room_spawns.cc)
    target_link_libraries(room_spawns_test PRIVATE tank_game Threads::Threads)
    add_test(NAME room_spawns COMMAND room_spawns_test)
endif()

configure_file(model/schema.sql schema.sql COPYONLY)
install(TARGETS TankTroubleServer RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES tinyorm/tinyorm/rules.json model/schema.sql DESTINATION ${CMAKE_INSTALL_DATADIR}/tanktrouble-server)
set(server_doc_dir ${CMAKE_INSTALL_DATADIR}/doc/tanktrouble-server)
install(FILES README.md DESTINATION ${server_doc_dir})
install(FILES LICENSE DESTINATION ${server_doc_dir} RENAME copyright)
install(FILES ev/LICENSE DESTINATION ${server_doc_dir} RENAME ev-LICENSE)
install(FILES tinyorm/LICENSE DESTINATION ${server_doc_dir} RENAME tinyorm-LICENSE)
install(FILES tinyorm/tinyorm/json-3.11.2/LICENSE.MIT DESTINATION ${server_doc_dir} RENAME json-LICENSE)

install(FILES packaging/spdlog-LICENSE DESTINATION ${server_doc_dir})
install(FILES tinyorm/tinyorm/mysql4cpp/spdlog/include/fmt/bundled/fmt.license.rst
        DESTINATION ${server_doc_dir})

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME "tanktrouble-server")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Multiplayer maze tank game server")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/xiaopeng-he/TankTroubleServer")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "TankTrouble contributors")
set(CPACK_DEBIAN_PACKAGE_SECTION games)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6 (>= 2.41), libstdc++6 (>= 14), libgcc-s1, libmariadb3")
set(CPACK_DEBIAN_PACKAGE_SUGGESTS "mariadb-server")
set(CPACK_STRIP_FILES ON)
set(CPACK_PRE_BUILD_SCRIPTS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/NormalizeDirectories.cmake")
include(CPack)
