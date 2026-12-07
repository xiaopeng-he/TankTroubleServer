#include "server/GameRoom.h"
#include "spawn_checks.h"
#include <algorithm>
#include <cstring>
#include <future>
#include <iostream>

namespace
{
    using namespace TankTrouble;

    double coordinate(uint64_t bits)
    {
        double value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    void playRoom(int capacity)
    {
        GameRoom room(capacity, "Spawn checks", capacity);
        std::set<uint8_t> members;
        for(int seat = 0; seat < capacity; ++seat)
            members.insert(room.newPlayer());
        room.setStatus(GameRoom::Playing);

        std::vector<std::pair<double, double>> openingMap;
        bool sawNewLayout = false;
        for(int round = 0; round < 8; ++round)
        {
            room.init();
            std::vector<std::pair<double, double>> walls;
            for(const auto& wall : room.getBlocksData())
                walls.emplace_back(coordinate(wall.centerX_), coordinate(wall.centerY_));
            std::sort(walls.begin(), walls.end());
            if(round == 0)
                openingMap = walls;
            else if(walls != openingMap)
                sawNewLayout = true;

            const auto board = room.getObjectsData();
            std::set<uint8_t> present;
            std::vector<Object::PosInfo> poses;
            for(const auto& tank : board.tanks_)
            {
                present.insert(tank.id_);
                poses.emplace_back(util::Vec(coordinate(tank.centerX_), coordinate(tank.centerY_)),
                                   coordinate(tank.angle_));
            }
            if(present != members || poses.size() != static_cast<std::size_t>(capacity) || !board.shells_.empty())
                throw std::runtime_error("New round did not start with all original players and an empty arena");
            spawn_checks::verify(poses, walls, HORIZON_GRID_NUMBER, VERTICAL_GRID_NUMBER, GRID_SIZE);
        }
        if(!sawNewLayout)
            throw std::runtime_error("Room reused the opening map through seven restarts");
    }
}

int main()
{
    try
    {
        std::vector<std::future<void>> rooms;
        for(int capacity : {2, 3, 4})
            rooms.push_back(std::async(std::launch::async, playRoom, capacity));
        for(auto& room : rooms)
            room.get();
    }
    catch(const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
