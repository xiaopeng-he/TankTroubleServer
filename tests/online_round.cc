#include "server/GameRoom.h"
#include <iostream>
#include <stdexcept>

namespace TankTrouble
{
    // Override only the spawn pose. Firing, collision checks, and round
    // transitions all go through the same methods as a live match.
    struct RoundTestArena
    {
        static void place(GameRoom& room, uint8_t id, double x, double y, double angle)
        {
            auto& tank = *room.objects.at(id);
            tank.resetNextPosition({util::Vec(x, y), angle});
            tank.moveToNextPosition();
        }
    };

    void require(bool condition, const char* message)
    {
        if(!condition)
            throw std::runtime_error(message);
    }

    int ammoOf(const GameRoom& room, uint8_t id)
    {
        for(const auto& tank : room.getObjectsData().tanks_)
            if(tank.id_ == id)
                return tank.ammo_;
        throw std::runtime_error("Expected a living tank");
    }

    void fourPlayerRound()
    {
        GameRoom room(1, "Four players", 4);
        const auto shooter = room.newPlayer();
        const auto first = room.newPlayer();
        const auto second = room.newPlayer();
        const auto last = room.newPlayer();
        room.setStatus(GameRoom::Playing);
        room.init();
        RoundTestArena::place(room, shooter, 197, 105, 0);
        RoundTestArena::place(room, first, 222, 105, 90);
        RoundTestArena::place(room, second, 222, 70, 270);
        RoundTestArena::place(room, last, 210, 330, 0);

        const int startingAmmo = ammoOf(room, shooter);
        room.control(first, GameRoom::Fire, true);
        room.control(shooter, GameRoom::Fire, true);
        room.control(shooter, GameRoom::Fire, true);
        require(ammoOf(room, shooter) == startingAmmo - 2, "Expected to spend two shots");
        require(!room.moveAll(), "Two hits on one tank ended a four-player round");
        require(room.getObjectsData().tanks_.size() == 3, "Duplicate hits removed two tanks");
        require(ammoOf(room, shooter) == startingAmmo, "Both spent shots must return on impact");

        // The first victim fired before being eliminated. Their shell finishes
        // its flight several ticks later, when its owner is gone.
        for(int tick = 0; tick < 30 && room.getObjectsData().tanks_.size() == 3; ++tick)
            require(!room.moveAll(), "Two living players must continue");
        const auto afterHit = room.getObjectsData();
        require(afterHit.tanks_.size() == 2 && afterHit.shells_.empty(), "Eliminated player's shot missed");
        require(ammoOf(room, shooter) == startingAmmo, "Wrong player received the eliminated owner's shot");
        require(room.getPlayersScore().at(shooter) == 0, "Scored before the last elimination");

        RoundTestArena::place(room, last, 222, 105, 90);
        room.control(last, GameRoom::Fire, true);
        room.control(shooter, GameRoom::Fire, true);
        require(room.moveAll(), "Eliminating the last opponent must end the round");
        const auto finished = room.getObjectsData();
        require(finished.tanks_.size() == 1 && finished.tanks_[0].id_ == shooter, "Unexpected winner");
        require(finished.tanks_[0].ammo_ == startingAmmo, "Winning shot must return on impact");
        require(finished.shells_.size() == 1, "Expected the last opponent's shot to remain in flight");
        require(room.getPlayersScore().at(shooter) == 1, "Winner should receive one point");

        room.control(shooter, GameRoom::Forward, true);
        room.control(shooter, GameRoom::Fire, true);
        for(int tick = 0; tick < 220; ++tick)
            require(!room.moveAll(), "Round scheduled another restart during the result display");
        const auto frozen = room.getObjectsData();
        require(frozen.tanks_.size() == 1 && frozen.shells_.size() == 1, "Object count changed after result");
        require(frozen.tanks_[0].centerX_ == finished.tanks_[0].centerX_ &&
                frozen.tanks_[0].ammo_ == finished.tanks_[0].ammo_, "Winner moved or fired after result");
        require(frozen.shells_[0].y_ == finished.shells_[0].y_, "Shell moved after result");
        require(room.getPlayersScore().at(shooter) == 1, "Repeated score during the result display");

        room.init();
        const auto restarted = room.getObjectsData();
        require(restarted.tanks_.size() == 4 && restarted.shells_.empty(), "All four tanks must respawn");
        room.control(shooter, GameRoom::Fire, true);
        require(room.getObjectsData().shells_.size() == 1, "New round still ignores input");
        require(!room.moveAll() && room.getPlayersScore().at(shooter) == 1, "Restart lost the match score");
    }

    void simultaneousElimination()
    {
        GameRoom room(2, "Draw", 2);
        const auto left = room.newPlayer();
        const auto right = room.newPlayer();
        room.setStatus(GameRoom::Playing);
        room.init();
        RoundTestArena::place(room, left, 197, 90, 0);
        RoundTestArena::place(room, right, 222, 90, 180);
        room.control(left, GameRoom::Fire, true);
        room.control(right, GameRoom::Fire, true);
        require(room.moveAll(), "A simultaneous elimination must start the next-round timer");
        require(room.getObjectsData().tanks_.empty(), "Both tanks must be eliminated");
        const auto scores = room.getPlayersScore();
        require(scores.at(left) == 0 && scores.at(right) == 0, "A draw awarded a point");
        require(!room.moveAll(), "Draw was resolved more than once");

        room.init();
        RoundTestArena::place(room, left, 197, 90, 0);
        RoundTestArena::place(room, right, 222, 90, 180);
        room.control(left, GameRoom::Fire, true);
        require(room.moveAll() && room.getPlayersScore().at(left) == 1,
                "The round following a draw must produce a winner");
    }
}

int main()
{
    try
    {
        TankTrouble::fourPlayerRound();
        TankTrouble::simultaneousElimination();
    }
    catch(const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
