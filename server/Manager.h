//
// Created by zr on 23-3-8.
//

#ifndef TANK_TROUBLE_SERVER_MANAGER_H
#define TANK_TROUBLE_SERVER_MANAGER_H
#include <list>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <unordered_map>
#include <vector>
#include "GameRoom.h"
#include "ev/reactor/Timer.h"
#include "Data.h"

namespace TankTrouble
{
    class Server;

    class Manager
    {
    public:
        typedef std::vector<GameRoom::RoomInfo> RoomInfoList;

        Manager(Server* server, int maxRooms);
        ~Manager();
        void start();
        void createRoom(const std::string& name, int cap);
        void joinRoom(int userId, uint8_t roomId);
        void quitRoom(int userId, bool disconnected = false);
        void control(int userId, int action, bool enable);

    private:
        void manage();
        void manageCreateRoom(const std::string& name, int cap);
        void manageJoinRoom(int userId, uint8_t roomId);
        void manageQuitRoom(int userId, bool disconnected);
        void manageControl(int userId, int action, bool enable);
        void manageGames();
        void updateRoomsInfo();
        void restartRoom(int roomId);

        Server* server;
        ev::reactor::EventLoop* managerLoop;
        std::thread managerThread;
        std::mutex mu;
        std::condition_variable cond;
        bool started;

        typedef std::unique_ptr<GameRoom> GameRoomPtr;
        typedef std::unordered_map<uint8_t, GameRoomPtr> GameRoomList;
        GameRoomList rooms;
        const std::size_t maxRooms;
        uint8_t nextRoomId;
        std::list<uint8_t> unjoinedRooms;
        std::unordered_map<uint8_t, ev::reactor::Timer::TimerId> restartTimers;
        std::unordered_map<int, PlayerInfo> playersInfo;
        std::unordered_map<uint8_t, std::unordered_set<int>> userIdsInRoom;
    };
}

#endif //TANK_TROUBLE_SERVER_MANAGER_H
