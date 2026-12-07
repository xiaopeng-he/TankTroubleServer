//
// Created by zr on 23-3-8.
//

#include "Manager.h"
#include "Server.h"
#include "GameRoom.h"
#include "ev/reactor/EventLoop.h"
#include <algorithm>
#include <cassert>
#include <limits>

namespace TankTrouble
{
    Manager::Manager(Server* server, int maxRooms):
        server(server),
        managerLoop(nullptr),
        started(false),
        maxRooms(std::clamp(maxRooms, 0, int(std::numeric_limits<uint8_t>::max()))),
        nextRoomId(1) {}

    Manager::~Manager()
    {
        if(started)
        {
            managerLoop->quit();
            managerThread.join();
        }
    }

    /************************************ Interfaces for server **************************************/

    void Manager::createRoom(const std::string& name, int cap)
    {managerLoop->queueInLoop([this, name, cap] () { manageCreateRoom(name, cap);});}

    void Manager::joinRoom(int userId, uint8_t roomId)
    {managerLoop->queueInLoop([this, userId, roomId] () { manageJoinRoom(userId, roomId);});}

    void Manager::quitRoom(int userId, bool disconnected)
    {
        managerLoop->queueInLoop([this, userId, disconnected] { manageQuitRoom(userId, disconnected); });
    }

    void Manager::control(int userId, int action, bool enable)
    {
        managerLoop->queueInLoop([this, userId, action, enable] () {
            manageControl(userId, action, enable);
        });
    }

    void Manager::start()
    {
        assert(started == false);
        managerThread = std::thread([this] () {manage();});
        {
            std::unique_lock<std::mutex> lk(mu);
            cond.wait(lk, [this](){return started;});
        }
    }

    /***************************************** Internal **********************************************/

    void Manager::manageCreateRoom(const std::string &name, int cap)
    {
        managerLoop->assertInLoopThread();
        if(cap < 2 || cap > 4)
            return;
        if(rooms.size() >= maxRooms)
        {
            if(unjoinedRooms.empty())
                return;
            rooms.erase(unjoinedRooms.front());
            unjoinedRooms.pop_front();
        }

        // Zero is reserved by the client for “not in a room”.
        while(rooms.count(nextRoomId))
            nextRoomId = nextRoomId == std::numeric_limits<uint8_t>::max() ? 1 : nextRoomId + 1;
        const auto roomId = nextRoomId;
        nextRoomId = roomId == std::numeric_limits<uint8_t>::max() ? 1 : roomId + 1;
        rooms.emplace(roomId, std::make_unique<GameRoom>(roomId, name, cap));
        unjoinedRooms.push_back(roomId);
        updateRoomsInfo();
    }

    void Manager::manageJoinRoom(int userId, uint8_t roomId)
    {
        managerLoop->assertInLoopThread();
        if(playersInfo.find(userId) != playersInfo.end())
        {
            server->joinRoomRespond(userId, roomId, Codec::ERR_IS_IN_ROOM);
            return;
        }
        if(rooms.find(roomId) == rooms.end())
        {
            server->joinRoomRespond(userId, roomId, Codec::ERR_ROOM_NOT_EXIST);
            return;
        }
        if(rooms[roomId]->info().roomStatus_ == GameRoom::Playing ||
            rooms[roomId]->info().playerNum_ == rooms[roomId]->info().roomCap_)
        {
            server->joinRoomRespond(userId, roomId, Codec::ERR_ROOM_FULL);
            return;
        }
        if(rooms[roomId]->info().roomStatus_ == GameRoom::New)
            unjoinedRooms.remove(roomId);
        uint8_t playerId = rooms[roomId]->newPlayer();
        playersInfo[userId] = PlayerInfo(roomId, playerId);
        userIdsInRoom[roomId].insert(userId);
        assert(rooms[roomId]->info().playerNum_ == userIdsInRoom[roomId].size());
        server->joinRoomRespond(userId, roomId, Codec::JOIN_ROOM_SUCCESS);
        updateRoomsInfo();
    }

    void Manager::manageQuitRoom(int userId, bool disconnected)
    {
        const auto playerEntry = playersInfo.find(userId);
        if(playerEntry == playersInfo.end())
        {
            if(disconnected)
                server->finishDisconnection(userId);
            return;
        }
        const auto player = playerEntry->second;
        if(rooms.find(player.roomId_) == rooms.end())
            return;
        uint32_t gameScore = rooms[player.roomId_]->playerQuit(player.playerId_);
        userIdsInRoom[player.roomId_].erase(userId);
        assert(rooms[player.roomId_]->info().playerNum_ == userIdsInRoom[player.roomId_].size());
        playersInfo.erase(userId);

        auto& room = *rooms[player.roomId_];
        if(room.info().roomStatus_ == GameRoom::Playing)
        {
            auto restart = restartTimers.find(player.roomId_);
            if(restart != restartTimers.end())
            {
                managerLoop->cancelTimer(restart->second);
                restartTimers.erase(restart);
            }
            room.setStatus(GameRoom::Waiting);
            server->notifyGameOff(userIdsInRoom[player.roomId_]);
        }
        if(room.info().playerNum_ == 0)
        {
            userIdsInRoom.erase(player.roomId_);
            rooms.erase(player.roomId_);
        }
        server->saveOnlineUserInfo(userId, gameScore);
        updateRoomsInfo();
    }

    void Manager::manageControl(int userId, int action, bool enable)
    {
        if(playersInfo.find(userId) == playersInfo.end())
            return;
        PlayerInfo player = playersInfo[userId];
        if(rooms.find(player.roomId_) == rooms.end())
            return;
        rooms[player.roomId_]->control(player.playerId_, action, enable);
    }

    void Manager::manage()
    {
        ev::reactor::EventLoop loop;
        {
            std::unique_lock<std::mutex> lk(mu);
            managerLoop = &loop;
            started = true;
            cond.notify_all();
        }
        loop.runEvery(0.01, [this] () {manageGames();});
        loop.loop();
        {
            std::unique_lock<std::mutex> lk(mu);
            managerLoop = nullptr;
        }
    }

    void Manager::updateRoomsInfo()
    {
        RoomInfoList infos;
        for(const auto& room: rooms)
            infos.push_back(room.second->info());
        server->roomsInfoBroadcast(infos);
    }

    void Manager::restartRoom(int roomId)
    {
        restartTimers[roomId] = managerLoop->runAfter(2.0, [this, roomId] () {
            restartTimers.erase(roomId);
            rooms.at(roomId)->init();
            ServerBlockDataList blocksData = rooms[roomId]->getBlocksData();
            server->blocksDataBroadcast(userIdsInRoom[roomId], std::move(blocksData));
        });
    }

    void Manager::manageGames()
    {
        for(auto& entry: rooms)
        {
            GameRoomPtr& room = entry.second;
            GameRoom::RoomInfo info = room->info();
            if(info.roomStatus_ == GameRoom::Waiting && info.playerNum_ == info.roomCap_)
            {
                room->setStatus(GameRoom::Playing);
                std::vector<std::pair<int, uint8_t>> players;
                for(int userId: userIdsInRoom[info.roomId_])
                {
                    uint8_t playerId = playersInfo[userId].playerId_;
                    players.emplace_back(userId, playerId);
                }
                server->notifyGameOn(players);
                // Returning room members keep their score when a seat is refilled.
                server->playersScoreBroadcast(userIdsInRoom[info.roomId_], room->getPlayersScore());
                room->init();
                ServerBlockDataList blocksData = room->getBlocksData();
                server->blocksDataBroadcast(userIdsInRoom[info.roomId_], std::move(blocksData));
            }
            else if(info.roomStatus_ == GameRoom::Playing)
            {
                const bool roundEnded = room->moveAll();
                ServerObjectsData objectsData = room->getObjectsData();
                server->objectsDataBroadcast(userIdsInRoom[info.roomId_], std::move(objectsData));
                if(roundEnded)
                {
                    restartRoom(room->info().roomId_);
                    auto scores = room->getPlayersScore();
                    server->playersScoreBroadcast(userIdsInRoom[info.roomId_], std::move(scores));
                }
            }
        }
    }
}
