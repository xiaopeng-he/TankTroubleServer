#pragma once
#include "server/GameRoom.h"

namespace TankTrouble
{
    struct RoundTestArena
    {
        static void place(GameRoom& room, uint8_t id, double x, double y, double angle)
        {
            auto& tank = *room.objects.at(id);
            tank.resetNextPosition({util::Vec(x, y), angle});
            tank.moveToNextPosition();
        }

        static Object::PosInfo pose(GameRoom& room, uint8_t id)
        {
            return room.objects.at(id)->getCurrentPosition();
        }

        static void setWalls(GameRoom& room, const std::vector<Block>& walls)
        {
            room.blocks.clear();
            for(const auto& wall : walls)
                room.blocks.emplace(wall.id(), wall);
            // The fixture has at most two walls. Include both in every cell so
            // the real collision routine checks their full shapes on each tick.
            for(auto& column : room.tankPossibleCollisionBlocks)
                for(auto& cell : column)
                {
                    cell.clear();
                    for(const auto& wall : walls)
                        cell.push_back(wall.id());
                }
        }

        static bool touchesWall(GameRoom& room, const Object::PosInfo& pose)
        {
            return room.tankHitsWall(pose);
        }
    };
}
