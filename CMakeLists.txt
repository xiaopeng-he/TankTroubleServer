cmake_minimum_required(VERSION 3.8)
project(TankTroubleServer)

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

add_subdirectory(tinyorm/tinyorm)
add_subdirectory(ev)

# The pinned ev revision uses these standard declarations without including their headers.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(reactor PRIVATE -includealgorithm -includecstdint)
    target_compile_options(net PRIVATE -includealgorithm -includecstdint)
endif()

link_directories(${SPDLOGD} ${EV})

add_executable(TankTroubleServer ${TankTroubleServer_SRC})

target_link_libraries(TankTroubleServer tank_game ${EV_LIB} ${TINYORM_LIB})

target_include_directories(TankTroubleServer PUBLIC
        ${CMAKE_SOURCE_DIR}
        ${CMAKE_SOURCE_DIR}/tinyorm
        ${CMAKE_SOURCE_DIR}/ev
        ${CMAKE_SOURCE_DIR}/ev/ev
    )

include(CTest)
if(BUILD_TESTING)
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
