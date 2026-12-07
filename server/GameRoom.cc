//
// Created by zr on 23-3-5.
//

#include "GameRoom.h"
#include "game/Tank.h"
#include "game/util/Math.h"
#include "game/Shell.h"
#include <cassert>
#include <cmath>

namespace TankTrouble
{
    static util::Vec topBorderCenter(static_cast<double>(GAME_VIEW_WIDTH) / 2, 2.0);
    static util::Vec leftBorderCenter(2.0, static_cast<double>(GAME_VIEW_HEIGHT) / 2);
    static util::Vec bottomBorderCenter(static_cast<double>(GAME_VIEW_WIDTH) / 2,
                                        static_cast<double>(GAME_VIEW_HEIGHT) - 2 - 1);
    static util::Vec rightBorderCenter(static_cast<double>(GAME_VIEW_WIDTH) - 2 - 1,
                                       static_cast<double>(GAME_VIEW_HEIGHT) / 2);

    GameRoom::GameRoom(int id, const std::string& name, int cap):
            roomInfo(id, name, cap, 0, New) {}

    /******************************* interfaces for manager ***********************************/

    GameRoom::RoomInfo GameRoom::info() const {return roomInfo;}

    ServerBlockDataList GameRoom::getBlocksData() const
    {
        ServerBlockDataList data;
        for(const auto& entry: blocks)
        {
            const Block& block = entry.second;
            data.emplace_back(block.isHorizon(), block.center());
        }
        return std::move(data);
    }

    ServerObjectsData GameRoom::getObjectsData() const
    {
        ServerObjectsData data;
        for(const auto& entry: objects)
        {
            const auto& obj = entry.second;
            Object::PosInfo pos = obj->getCurrentPosition();
            if(obj->type() == OBJ_SHELL)
                data.shells_.emplace_back(pos.pos.x(), pos.pos.y());
            else
                data.tanks_.emplace_back(entry.first, pos, static_cast<const Tank&>(*obj).remainShells());
        }
        return std::move(data);
    }

    std::unordered_map<uint8_t, uint32_t> GameRoom::getPlayersScore() const {return players;}

    void GameRoom::control(int playerId, int action, bool enable)
    {
        auto object = objects.find(playerId);
        if(roundFinished || roomInfo.roomStatus_ != Playing ||
           object == objects.end() || object->second->type() != OBJ_TANK)
            return;
        Tank* playerTank = static_cast<Tank*>(object->second.get());
        switch (action)
        {
            case Forward: playerTank->forward(enable); break;
            case Backward: playerTank->backward(enable); break;
            case RotateCW: playerTank->rotateCW(enable); break;
            case RotateCCW: playerTank->rotateCCW(enable); break;
            case Fire: fire(playerTank); break;
            default: break;
        }
    }

    void GameRoom::setStatus(GameRoom::RoomStatus newStatus) {roomInfo.roomStatus_ = newStatus;}

    uint8_t GameRoom::newPlayer()
    {
        assert(roomInfo.roomStatus_ != Playing && roomInfo.playerNum_ < roomInfo.roomCap_);
        uint8_t playerId = idManager.getTankId();
        players[playerId] = 0;
        roomInfo.playerNum_++;
        if(roomInfo.roomStatus_ == New)
            roomInfo.roomStatus_ = Waiting;
        return playerId;
    }

    uint32_t GameRoom::playerQuit(uint8_t playerId)
    {
        uint32_t score = players[playerId];
        players.erase(playerId);
        idManager.returnTankId(playerId);
        roomInfo.playerNum_--;
        return score;
    }

    void GameRoom::init()
    {
        idManager.reset();
        objects.clear();
        blocks.clear();
        deletedObjs.clear();
        for(int i = 0; i < HORIZON_GRID_NUMBER; i++)
            for(int j = 0; j < VERTICAL_GRID_NUMBER; j++)
            {
                tankPossibleCollisionBlocks[i][j].clear();
                for(int k = 0; k < 8; k++)
                    shellPossibleCollisionBlocks[i][j][k].clear();
            }
        initBlocks();
        std::vector<Object::PosInfo> playerPositions = getRandomPositions(
                static_cast<int>(players.size()));
        int i = 0;
        for(const auto& player: players)
        {
            std::unique_ptr<Object> tank(
                    new Tank(player.first, playerPositions[i].pos, playerPositions[i].angle));
            objects[tank->id()] = std::move(tank);
            i++;
        }
        roundFinished = false;
    }

    bool GameRoom::moveAll()
    {
        if(roundFinished)
            return false;
        deletedObjs.clear();
        for(auto& entry: objects)
        {
            std::unique_ptr<Object>& obj = entry.second;
            Object::PosInfo cur = obj->getCurrentPosition();
            bool countdown = false;
            if(obj->type() == OBJ_SHELL)
            {
                const auto next = obj->getNextPosition(0, 0);
                auto* shell = dynamic_cast<Shell*>(obj.get());
                int id = checkShellCollision(cur, next);
                if(id < 0 || id > MAX_TANK_ID)
                {
                    obj->resetNextPosition(getBouncedPosition(cur, next, id));
                    countdown = true;
                }
                else if(id)
                {
                    if((id != shell->tankId() || shell->ttl() < Shell::INITIAL_TTL))
                    {
                        deletedObjs.insert(id);
                        deletedObjs.insert(shell->id());
                    }
                }
                if(countdown && shell->countDown() <= 0)
                    deletedObjs.insert(shell->id());
            }
            else
            {
                obj->resetNextPosition(nextTankPosition(cur, obj->getMovingStatus()));
            }
        }

        // All collisions use the same start-of-tick tank positions.
        for(int id: deletedObjs)
        {
            const auto object = objects.find(id);
            if(object->second->type() == OBJ_SHELL)
            {
                const auto& shell = static_cast<const Shell&>(*object->second);
                const auto owner = objects.find(shell.tankId());
                if(owner != objects.end())
                    static_cast<Tank&>(*owner->second).getRemainShell();
            }
            objects.erase(object);
        }
        for(auto& entry: objects)
            entry.second->moveToNextPosition();

        auto winner = players.end();
        for(auto player = players.begin(); player != players.end(); ++player)
        {
            if(objects.count(player->first) == 0)
                continue;
            if(winner != players.end())
                return false;
            winner = player;
        }
        if(winner != players.end())
            ++winner->second;
        roundFinished = true;
        return true;
    }

    /************************************* internal ***************************************/

    void GameRoom::initBlocks()
    {
        maze.generate();
        auto blockPositions = maze.getBlockPositions();
        for(const auto& b: blockPositions)
        {
            Block block(idManager.getBlockId(), b.first, b.second);
            assert(blocks.find(block.id()) == blocks.end());
            blocks[block.id()] = block;
            //将block添加到其相邻六个格子对应的碰撞可能列表中
            int gx = (block.start().x() - GRID_SIZE / 2 > 0) ?
                     MAP_REAL_X_TO_GRID_X(block.start().x() - GRID_SIZE / 2) : -1;
            int gy = (block.start().y() - GRID_SIZE / 2 > 0) ?
                     MAP_REAL_Y_TO_GRID_Y(block.start().y() - GRID_SIZE / 2) : -1;;
            if(block.isHorizon())
            {
                if(gx >= 0)
                {
                    //左上
                    shellPossibleCollisionBlocks[gx][gy][DOWNWARDS].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][DOWNWARDS_RIGHT].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][RIGHT].push_back(block.id());
                    tankPossibleCollisionBlocks[gx][gy].push_back(block.id());
                    //左下
                    gy += 1;
                    shellPossibleCollisionBlocks[gx][gy][UPWARDS].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][UPWARDS_RIGHT].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][RIGHT].push_back(block.id());
                    tankPossibleCollisionBlocks[gx][gy].push_back(block.id());
                    gy -= 1;
                }
                //上中
                gx += 1;
                shellPossibleCollisionBlocks[gx][gy][DOWNWARDS].push_back(block.id());
                shellPossibleCollisionBlocks[gx][gy][DOWNWARDS_RIGHT].push_back(block.id());
                shellPossibleCollisionBlocks[gx][gy][DOWNWARDS_LEFT].push_back(block.id());
                tankPossibleCollisionBlocks[gx][gy].push_back(block.id());
                //下中
                gy += 1;
                shellPossibleCollisionBlocks[gx][gy][UPWARDS].push_back(block.id());
                shellPossibleCollisionBlocks[gx][gy][UPWARDS_RIGHT].push_back(block.id());
                shellPossibleCollisionBlocks[gx][gy][UPWARDS_LEFT].push_back(block.id());
                tankPossibleCollisionBlocks[gx][gy].push_back(block.id());
                gy -= 1; gx += 1;
                if(gx < HORIZON_GRID_NUMBER)
                {
                    //右上
                    shellPossibleCollisionBlocks[gx][gy][DOWNWARDS].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][DOWNWARDS_LEFT].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][LEFT].push_back(block.id());
                    tankPossibleCollisionBlocks[gx][gy].push_back(block.id());
                    //右下
                    gy += 1;
                    shellPossibleCollisionBlocks[gx][gy][UPWARDS].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][UPWARDS_LEFT].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][LEFT].push_back(block.id());
                    tankPossibleCollisionBlocks[gx][gy].push_back(block.id());
                }
            }
            else
            {
                if(gy >= 0)
                {
                    //左上
                    shellPossibleCollisionBlocks[gx][gy][DOWNWARDS].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][DOWNWARDS_RIGHT].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][RIGHT].push_back(block.id());
                    tankPossibleCollisionBlocks[gx][gy].push_back(block.id());
                    //右上
                    gx += 1;
                    shellPossibleCollisionBlocks[gx][gy][DOWNWARDS].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][DOWNWARDS_LEFT].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][LEFT].push_back(block.id());
                    tankPossibleCollisionBlocks[gx][gy].push_back(block.id());
                    gx -= 1;
                }
                //左中
                gy += 1;
                shellPossibleCollisionBlocks[gx][gy][RIGHT].push_back(block.id());
                shellPossibleCollisionBlocks[gx][gy][UPWARDS_RIGHT].push_back(block.id());
                shellPossibleCollisionBlocks[gx][gy][DOWNWARDS_RIGHT].push_back(block.id());
                tankPossibleCollisionBlocks[gx][gy].push_back(block.id());
                //右中
                gx += 1;
                shellPossibleCollisionBlocks[gx][gy][LEFT].push_back(block.id());
                shellPossibleCollisionBlocks[gx][gy][UPWARDS_LEFT].push_back(block.id());
                shellPossibleCollisionBlocks[gx][gy][DOWNWARDS_LEFT].push_back(block.id());
                tankPossibleCollisionBlocks[gx][gy].push_back(block.id());
                gx -= 1; gy += 1;
                if(gy < VERTICAL_GRID_NUMBER)
                {
                    //左下
                    shellPossibleCollisionBlocks[gx][gy][UPWARDS].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][RIGHT].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][UPWARDS_RIGHT].push_back(block.id());
                    tankPossibleCollisionBlocks[gx][gy].push_back(block.id());
                    //右下
                    gx += 1;
                    shellPossibleCollisionBlocks[gx][gy][UPWARDS].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][LEFT].push_back(block.id());
                    shellPossibleCollisionBlocks[gx][gy][UPWARDS_LEFT].push_back(block.id());
                    tankPossibleCollisionBlocks[gx][gy].push_back(block.id());
                }
            }
        }
    }

    int GameRoom::checkShellCollision(const Object::PosInfo& curPos, const Object::PosInfo& nextPos)
    {
        int collisionBlock = checkShellBlockCollision(curPos, nextPos);
        if(collisionBlock) return collisionBlock;
        return checkShellTankCollision(curPos, nextPos);
    }

    int GameRoom::checkShellBlockCollision(const Object::PosInfo& curPos, const Object::PosInfo& nextPos)
    {
        if(nextPos.pos.x() < Shell::RADIUS + Block::BLOCK_WIDTH || nextPos.pos.x() > GAME_VIEW_WIDTH - 1 - Block::BLOCK_WIDTH)
            return VERTICAL_BORDER_ID;
        if(nextPos.pos.y() < Shell::RADIUS + Block::BLOCK_WIDTH || nextPos.pos.y() > GAME_VIEW_HEIGHT - 1 - Block::BLOCK_WIDTH)
            return HORIZON_BORDER_ID;

        util::Vec grid(MAP_REAL_TO_GRID(curPos.pos.x(), curPos.pos.y()));
        static double degreeRange[] = {0.0, 90.0, 180.0, 270.0, 360.0};
        static int directions[] = {RIGHT, UPWARDS_RIGHT, UPWARDS, UPWARDS_LEFT,
                                   LEFT, DOWNWARDS_LEFT, DOWNWARDS, DOWNWARDS_RIGHT};
        int dir = 0;
        for(int i = 0; i < 4; i++)
        {
            if(curPos.angle == degreeRange[i])
            {
                dir = directions[2 * i];
                break;
            }
            else if(curPos.angle > degreeRange[i] && curPos.angle < degreeRange[i + 1])
            {
                dir = directions[2 * i + 1];
                break;
            }
        }
        for(int blockId: shellPossibleCollisionBlocks[static_cast<int>(grid.x())][static_cast<int>(grid.y())][dir])
        {
            Block block = blocks[blockId];
            util::Vec v1 = block.isHorizon() ? util::Vec(1, 0) : util::Vec(0, 1);
            util::Vec v2 = block.isHorizon() ? util::Vec(0, 1) : util::Vec(1, 0);
            if(util::checkRectCircleCollision(v1, v2, block.center(), nextPos.pos,
                                              block.width(), block.height(), Shell::RADIUS))
                return blockId;
        }
        return 0;
    }

    int GameRoom::checkShellTankCollision(const Object::PosInfo& curPos, const Object::PosInfo& nextPos)
    {
        for(int id = MIN_TANK_ID; id <= MAX_TANK_ID; id++)
        {
            if(objects.find(id) == objects.end())
                continue;
            Tank* tank = dynamic_cast<Tank*>(objects[id].get());
            auto axis = util::getUnitVectors(tank->getCurrentPosition().angle);
            if(util::checkRectCircleCollision(axis.first, axis.second, tank->getCurrentPosition().pos, nextPos.pos,
                                              Tank::TANK_WIDTH - 2, Tank::TANK_HEIGHT - 2, Shell::RADIUS))
                return id;
        }
        return 0;
    }

    bool GameRoom::tankHitsWall(const Object::PosInfo& pose, util::Vec* separation) const
    {
        const auto hits = [&](bool horizontal, const util::Vec& center, double width, double length) {
            if(!util::checkRectRectCollision(horizontal ? 0.0 : 90.0, center, width, length,
                                             pose.angle, pose.pos, Tank::TANK_WIDTH, Tank::TANK_HEIGHT))
                return false;

            if(separation)
            {
                const auto forward = util::getUnitVector(pose.angle);
                const double cos = std::abs(forward.x()), sin = std::abs(forward.y());
                const double spanX = cos * Tank::TANK_HEIGHT + sin * Tank::TANK_WIDTH;
                const double spanY = sin * Tank::TANK_HEIGHT + cos * Tank::TANK_WIDTH;
                const auto delta = pose.pos - center;
                const double overlapX = (spanX + (horizontal ? length : width)) / 2 - std::abs(delta.x());
                const double overlapY = (spanY + (horizontal ? width : length)) / 2 - std::abs(delta.y());
                // Clear the nearer wall face, including a short wall's end cap.
                constexpr double clearance = 1e-7;
                *separation = overlapX <= overlapY ?
                        util::Vec(std::copysign(overlapX + clearance, delta.x()), 0) :
                        util::Vec(0, std::copysign(overlapY + clearance, delta.y()));
            }
            return true;
        };

        const int x = static_cast<int>(MAP_REAL_X_TO_GRID_X(pose.pos.x()));
        const int y = static_cast<int>(MAP_REAL_Y_TO_GRID_Y(pose.pos.y()));
        for(int id : tankPossibleCollisionBlocks[x][y])
        {
            const auto& wall = blocks.at(id);
            if(hits(wall.isHorizon(), wall.center(), wall.width(), wall.height()))
                return true;
        }
        return hits(false, leftBorderCenter, 4, GAME_VIEW_HEIGHT) ||
               hits(false, rightBorderCenter, 4, GAME_VIEW_HEIGHT) ||
               hits(true, topBorderCenter, 4, GAME_VIEW_WIDTH) ||
               hits(true, bottomBorderCenter, 4, GAME_VIEW_WIDTH);
    }

    Object::PosInfo GameRoom::nextTankPosition(const Object::PosInfo& current, int movingStatus) const
    {
        const auto desired = Tank::getNextPosition(current, movingStatus, 0, 0);
        if(desired == current || !tankHitsWall(desired))
            return desired;

        auto pivot = current;
        if(desired.angle != current.angle)
        {
            pivot.angle = desired.angle;
            // A rotating rectangular hull may need a fraction of a pixel of clearance on two faces.
            for(int face = 0; face < 2; ++face)
            {
                util::Vec separation;
                if(!tankHitsWall(pivot, &separation))
                    break;
                const auto shifted = pivot.pos + separation;
                if((shifted - current.pos).norm() > TANK_MOVING_STEP)
                    break;
                pivot.pos = shifted;
            }
            if(tankHitsWall(pivot))
                pivot = current;
        }

        auto travel = desired.pos - current.pos;
        if(pivot.angle != desired.angle)
            travel = Tank::getNextPosition(current, movingStatus & ~(ROTATING_CW | ROTATING_CCW), 0, 0).pos -
                     current.pos;
        const double distance = travel.norm();
        if(distance == 0)
            return pivot;
        const double budget = TANK_MOVING_STEP - (pivot.pos - current.pos).norm();
        if(distance > budget)
            travel = util::Vec(travel.x() * budget / distance, travel.y() * budget / distance);

        Object::PosInfo slide(pivot.pos + travel, pivot.angle);
        if(!tankHitsWall(slide))
            return slide;
        util::Vec primary(travel.x(), 0), secondary(0, travel.y());
        if(std::abs(travel.y()) > std::abs(travel.x()))
            primary.swap(secondary);
        for(const auto& component : {primary, secondary})
        {
            if(component.x() == 0 && component.y() == 0)
                continue;
            slide.pos = pivot.pos + component;
            if(!tankHitsWall(slide))
                return slide;
        }
        return pivot;
    }

    Object::PosInfo GameRoom::getBouncedPosition(const Object::PosInfo& cur, const Object::PosInfo& next, int blockId)
    {
        Object::PosInfo bounced = next;
        if(blockId < 0)
        {
            bounced.angle = (blockId == VERTICAL_BORDER_ID) ? util::angleFlipY(next.angle) : util::angleFlipX(next.angle);
            return bounced;
        }
        Block block = blocks[blockId];
        for(int i = 0; i < 4; i++)
        {
            std::pair<util::Vec, util::Vec> b = block.border(i);
            if(!util::intersectionOfSegments(cur.pos, next.pos, b.first, b.second, &bounced.pos))
                continue;
            if(i < 2)
                bounced.angle = util::angleFlipX(cur.angle);
            else
                bounced.angle = util::angleFlipY(cur.angle);
        }
        return bounced;
    }

    std::vector<Object::PosInfo> GameRoom::getRandomPositions(int num)
    {
        std::vector<Object::PosInfo> pos;
        std::unordered_set<std::pair<int, int>, PairHash> s;
        while(s.size() < num)
        {
            int x = util::getRandomNumber(0, HORIZON_GRID_NUMBER - 1);
            int y = util::getRandomNumber(0, VERTICAL_GRID_NUMBER - 1);
            s.insert(std::make_pair(x, y));
        }
        for(const auto& p: s)
        {
            int i = util::getRandomNumber(0, 3);
            pos.emplace_back(util::Vec(MAP_GRID_TO_REAL(p.first, p.second)), i * 90.0);
        }
        return pos;
    }

    void GameRoom::fire(Tank* tank)
    {
        if(tank->remainShells() == 0)
            return;
        std::unique_ptr<Object> shell(tank->makeShell(idManager.getShellId()));
        objects[shell->id()] = std::move(shell);
    }
}
