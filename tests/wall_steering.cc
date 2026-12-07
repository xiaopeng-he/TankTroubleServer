#include "round_test_arena.h"
#include "game/Tank.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace TankTrouble;

namespace
{
    const Block vertical(11, util::Vec(240, 150), util::Vec(240, 210));
    const Block horizontal(12, util::Vec(180, 180), util::Vec(240, 180));

    void require(bool condition, const char* message)
    {
        if(!condition)
            throw std::runtime_error(message);
    }

    struct Arena
    {
        GameRoom room{1, "Steering", 2};
        const uint8_t driver = room.newPlayer();

        Arena(std::vector<Block> walls, double x, double y, double angle)
        {
            room.newPlayer();
            room.setStatus(GameRoom::Playing);
            room.init();
            RoundTestArena::setWalls(room, walls);
            RoundTestArena::place(room, driver, x, y, angle);
            require(!RoundTestArena::touchesWall(room, pose()), "Initial pose intersects a wall");
        }

        Object::PosInfo pose() {return RoundTestArena::pose(room, driver);}

        void control(GameRoom::Action action, bool enable = true)
        {
            room.control(driver, action, enable);
        }

        Object::PosInfo drive(int ticks)
        {
            for(int i = 0; i < ticks; ++i)
            {
                const auto old = pose();
                require(!room.moveAll(), "Driving ended the round");
                const auto next = pose();
                require(!RoundTestArena::touchesWall(room, next), "Tank overlaps a wall after movement");
                require((next.pos - old.pos).norm() <= TANK_MOVING_STEP + 1e-8, "Tank exceeded its speed");
                require(next.pos.x() >= 0 && next.pos.x() < GAME_VIEW_WIDTH &&
                        next.pos.y() >= 0 && next.pos.y() < GAME_VIEW_HEIGHT, "Tank escaped the board");
            }
            return pose();
        }
    };

    void verticalSlide(bool reverse)
    {
        Arena arena({vertical}, 220, 190, reverse ? 225 : 45);
        arena.control(reverse ? GameRoom::Backward : GameRoom::Forward);
        auto end = arena.drive(20);
        require(end.pos.y() < 177 && end.pos.x() < 222, "Angled travel should slide up the vertical wall");
    }

    void edgeAndCorner()
    {
        Arena horizontalSlide({horizontal}, 197, 160, 315);
        horizontalSlide.control(GameRoom::Forward);
        require(horizontalSlide.drive(20).pos.x() > 210, "Tank failed to slide along a horizontal wall");

        Arena border({}, 22, 180, 135);
        border.control(GameRoom::Forward);
        auto edge = border.drive(20);
        require(edge.pos.y() < 167 && edge.pos.x() > 20, "Tank failed to slide along the arena border");

        Arena corner({vertical, horizontal}, 220, 160, 315);
        corner.control(GameRoom::Forward);
        auto blocked = corner.drive(20);
        require(blocked.pos.x() < 222 && blocked.pos.y() < 162, "Tank crossed a closed corner");
        require(corner.drive(8) == blocked, "Tank drifted while pressed against both walls");
        corner.control(GameRoom::Backward);
        auto backedOut = corner.drive(12);
        require(backedOut.pos.x() < 214 && backedOut.pos.y() < 154, "Tank failed to reverse out of the corner");
        corner.control(GameRoom::Backward, false);
        require(corner.drive(25) == backedOut, "Tank moved without input");
    }

    void turnWhileFlush()
    {
        // At angle zero the nose is exactly 14 pixels from the wall's face.
        Arena flush({vertical}, 224, 180, 0);
        auto start = flush.pose();
        flush.control(GameRoom::Forward);
        require(flush.drive(4) == start, "Head-on throttle moved through a wall");
        flush.control(GameRoom::RotateCCW);
        require(flush.drive(10).angle == 30, "Holding throttle against the wall jammed steering");

        Arena ceiling({}, 325, 18, 90);
        ceiling.control(GameRoom::RotateCW);
        require(ceiling.drive(10).angle == 60, "Upper edge jammed a stationary turn");
    }

    void freeMovement()
    {
        Arena arena({}, 100, 100, 30);
        auto expected = arena.pose();
        arena.control(GameRoom::Forward);
        arena.control(GameRoom::RotateCW);
        for(int i = 0; i < 30; ++i)
        {
            expected = Tank::getNextPosition(expected, MOVING_FORWARD | ROTATING_CW, 0, 0);
            require(arena.drive(1) == expected, "Free steering diverged from normal tank movement");
        }
    }

    void rejectedTurnKeepsHeading()
    {
        const Block top(11, util::Vec(150, 160), util::Vec(270, 160));
        const Block bottom(12, util::Vec(150, 184), util::Vec(270, 184));
        Arena narrow({top, bottom}, 180, 172, 0);
        narrow.control(GameRoom::Forward);
        narrow.control(GameRoom::RotateCCW);
        auto end = narrow.drive(15);
        require(end.angle == 0 && end.pos.x() == 195 && end.pos.y() == 172,
                "A blocked turn changed movement along the original heading");
    }
}

int main()
{
    try
    {
        verticalSlide(false);
        verticalSlide(true);
        edgeAndCorner();
        turnWhileFlush();
        freeMovement();
        rejectedTurnKeepsHeading();
    }
    catch(const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
