#pragma once
#include <array>
#include <cmath>
#include <queue>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

namespace spawn_checks
{
    // Reconstruct passable edges from the wall centers actually published to
    // players. A midpoint on the half-cell lattice identifies each blocked edge.
    template<class Pose>
    void verify(const std::vector<Pose>& poses, const std::vector<std::pair<double, double>>& wallCenters,
                int columns, int rows, double cellSize)
    {
        using Cell = std::pair<int, int>;
        const std::array<Cell, 4> directions{{{1, 0}, {0, -1}, {-1, 0}, {0, 1}}};
        std::set<Cell> walls;
        for(const auto& center : wallCenters)
            walls.emplace(std::lround(2 * center.first / cellSize), std::lround(2 * center.second / cellSize));

        auto canMove = [&](Cell from, Cell direction) {
            const auto [dx, dy] = direction;
            const auto [x, y] = from;
            return x + dx >= 0 && x + dx < columns && y + dy >= 0 && y + dy < rows &&
                   !walls.count({2 * x + 1 + dx, 2 * y + 1 + dy});
        };
        auto index = [columns](Cell cell) { return cell.second * columns + cell.first; };
        std::vector<Cell> cells;
        for(const auto& pose : poses)
        {
            const double x = pose.pos.x(), y = pose.pos.y();
            if(!(x >= 0 && x < columns * cellSize && y >= 0 && y < rows * cellSize))
                throw std::runtime_error("Spawn is outside the arena");
            const Cell cell{static_cast<int>(x / cellSize), static_cast<int>(y / cellSize)};
            if(x != (cell.first + 0.5) * cellSize || y != (cell.second + 0.5) * cellSize)
                throw std::runtime_error("Tank did not spawn in the center of its cell");
            if(!(pose.angle >= 0 && pose.angle < 360) || std::fmod(pose.angle, 90) != 0 ||
               !canMove(cell, directions[static_cast<int>(pose.angle / 90)]))
                throw std::runtime_error("Spawn heading does not point down a passable corridor");
            cells.push_back(cell);
        }

        for(std::size_t i = 0; i < cells.size(); ++i)
        {
            const Cell start = cells[i];
            std::vector<int> distance(columns * rows, -1);
            std::queue<Cell> frontier;
            distance[index(start)] = 0;
            frontier.push(start);
            while(!frontier.empty())
            {
                Cell current = frontier.front();
                frontier.pop();
                for(auto step : directions)
                {
                    Cell next{current.first + step.first, current.second + step.second};
                    if(!canMove(current, step) || distance[index(next)] >= 0)
                        continue;
                    distance[index(next)] = distance[index(current)] + 1;
                    frontier.push(next);
                }
            }

            for(std::size_t j = i + 1; j < cells.size(); ++j)
            {
                const Cell end = cells[j];
                if(distance[index(end)] < 4)
                    throw std::runtime_error("Spawn pair is unreachable or fewer than four steps apart");
                const int dx = end.first - start.first, dy = end.second - start.second;
                if(dx != 0 && dy != 0)
                    continue;
                const Cell step{(dx > 0) - (dx < 0), (dy > 0) - (dy < 0)};
                Cell ray = start;
                while(ray != end && canMove(ray, step))
                    ray = {ray.first + step.first, ray.second + step.second};
                if(ray == end)
                    throw std::runtime_error("Two tanks started on an unobstructed straight lane");
            }
        }
    }
}
